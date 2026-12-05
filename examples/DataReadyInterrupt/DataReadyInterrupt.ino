#include <Wire.h>
#include <UUtzinger_BMM350.h>

// Set this to the GPIO wired to the sensor's INT pin.
#if defined(ARDUINO_AVR_UNO)
constexpr uint8_t kDataReadyPin = 2;
#else
constexpr uint8_t kDataReadyPin = 6;
#endif
constexpr uint32_t kPrintEvery = 5; // Read every sample and print a subset at 115200 baud.
UUtzinger_BMM350 sensor;

struct DataReady
{
    uint32_t count;
    uint32_t timestampUs;
};

#if defined(ESP32)
portMUX_TYPE irqLock = portMUX_INITIALIZER_UNLOCKED;
#define IRQ_ISR_ENTER() portENTER_CRITICAL_ISR(&irqLock)
#define IRQ_ISR_EXIT() portEXIT_CRITICAL_ISR(&irqLock)
#define IRQ_ENTER() portENTER_CRITICAL(&irqLock)
#define IRQ_EXIT() portEXIT_CRITICAL(&irqLock)
#else
// Single-core targets: masking interrupts makes the snapshot atomic.
#define IRQ_ISR_ENTER()
#define IRQ_ISR_EXIT()
#define IRQ_ENTER() noInterrupts()
#define IRQ_EXIT() interrupts()
#endif
#ifndef ARDUINO_ISR_ATTR
#define ARDUINO_ISR_ATTR
#endif
volatile DataReady irq{};
bool ready = false;
uint32_t servicedEdges = 0;
uint32_t samples = 0;
uint32_t errors = 0;
int8_t lastError = BMM350_OK;
uint32_t lastAttemptUs = 0;
uint32_t coalescedEdges = 0;

void ARDUINO_ISR_ATTR onDataReady()
{
    // The ISR records the event. Wire and Serial run in loop().
    const uint32_t nowUs = micros();
    IRQ_ISR_ENTER();
    ++irq.count;
    irq.timestampUs = nowUs;
    IRQ_ISR_EXIT();
}

DataReady snapshotDataReady()
{
    // Copy the timestamp and edge count together across cores or against the ISR.
    IRQ_ENTER();
    const DataReady snapshot{irq.count, irq.timestampUs};
    IRQ_EXIT();
    return snapshot;
}

bool ok(const char* operation, int8_t status)
{
    if (status == BMM350_OK)
    {
        return true;
    }
    Serial.print(operation);
    Serial.print(" failed (");
    Serial.print(status);
    Serial.println(")");
    return false;
}

void setup()
{
    Serial.begin(115200);
    const uint32_t startedMs = millis();
    while (!Serial && millis() - startedMs < 2000)
    {
        delay(1);
    }

#if defined(ESP32)
    if (!Wire.begin())
    {
        Serial.println("I2C setup failed.");
        return;
    }
#else
    Wire.begin(); // Some cores return void.
#endif
    Wire.setClock(100000);
    if (!ok("Initialize BMM350", sensor.begin(Wire)))
    {
        return;
    }
    // Read the effective settings back because Bosch may limit averaging at high rates.
    if (!ok("Set sampling", sensor.setSampling(BMM350_DATA_RATE_25HZ, BMM350_AVERAGING_4)))
    {
        return;
    }
    bmm350_data_rates rate{};
    bmm350_performance_parameters averaging{};
    if (!ok("Read sampling", sensor.getSampling(rate, averaging)))
    {
        return;
    }
    Serial.print("chip=0x");
    Serial.print(sensor.chipId(), HEX);
    Serial.print(" odr=0x");
    Serial.print(static_cast<uint8_t>(rate), HEX);
    Serial.print(" averaging=0x");
    Serial.println(static_cast<uint8_t>(averaging), HEX);

    // Attach the host interrupt before enabling the sensor's latched output.
    pinMode(kDataReadyPin, INPUT);
    const auto interrupt = digitalPinToInterrupt(kDataReadyPin);
#if defined(NOT_AN_INTERRUPT)
    if (interrupt == NOT_AN_INTERRUPT)
    {
        Serial.println("Choose an interrupt-capable data-ready pin.");
        return;
    }
#endif
    attachInterrupt(interrupt, onDataReady, RISING);
    ready = ok("Enable data-ready output", sensor.setDataReadyOutput(true));
    if (!ready)
    {
        detachInterrupt(interrupt);
        return;
    }
    Serial.println("time_us,x_uT,y_uT,z_uT,die_temperature_C");
}

int8_t readSample(uint32_t timestampUs)
{
    UUtzinger_BMM350::Sample sample{};
    const int8_t status = sensor.readSample(sample);
    if (status == BMM350_OK)
    {
        if (++samples % kPrintEvery == 0)
        {
            Serial.print(timestampUs);
            Serial.print(',');
            Serial.print(sample.x_uT, 2);
            Serial.print(',');
            Serial.print(sample.y_uT, 2);
            Serial.print(',');
            Serial.print(sample.z_uT, 2);
            Serial.print(',');
            Serial.println(sample.temperature_C, 2);
        }
    }
    else if (status != UUtzinger_BMM350::kNoNewData)
    {
        ++errors;
        lastError = status;
    }
    return status;
}

void printStatus(uint32_t edgeCount)
{
    static uint32_t lastReportMs = millis();
    static uint32_t previousSamples = 0;
    const uint32_t nowMs = millis();
    const uint32_t elapsedMs = nowMs - lastReportMs;
    if (elapsedMs >= 1000)
    {
        Serial.print("status samples=");
        Serial.print(samples);
        Serial.print(" rate_hz=");
        Serial.print((samples - previousSamples) * 1000.0 / elapsedMs, 1);
        Serial.print(" edges=");
        Serial.print(edgeCount);
        Serial.print(" coalesced_edges=");
        Serial.print(coalescedEdges);
        Serial.print(" errors=");
        Serial.print(errors);
        Serial.print(" last_error=");
        Serial.println(lastError);
        previousSamples = samples;
        lastReportMs = nowMs;
    }
}

void loop()
{
    if (!ready)
    {
        delay(1000);
        return;
    }

    const DataReady edge = snapshotDataReady();
    const uint32_t nowUs = micros();
    const uint32_t newEdges = edge.count - servicedEdges;
    // A latched pin may already be high at startup or after a failed status
    // read. Check the level as well as the edge, with a short retry interval.
    if (newEdges != 0 || (digitalRead(kDataReadyPin) == HIGH && nowUs - lastAttemptUs >= 2000))
    {
        if (newEdges != 0)
        {
            coalescedEdges += newEdges - 1;
            servicedEdges = edge.count;
        }
        lastAttemptUs = nowUs;
        readSample(newEdges != 0 ? edge.timestampUs : nowUs);
    }
    printStatus(edge.count);
    delay(1);
}

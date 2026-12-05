#include <Wire.h>
#include <UUtzinger_BMM350.h>

// Change this to match your wiring. Activity v2 connects INT to Feather GPIO6.
constexpr uint8_t kDataReadyPin = 6;
constexpr uint32_t kPrintEvery = 5; // Read every sample and print a subset at 115200 baud.
UUtzinger_BMM350 sensor;

struct DataReady
{
    uint32_t count;
    uint32_t timestampUs;
};

portMUX_TYPE irqLock = portMUX_INITIALIZER_UNLOCKED;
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
    portENTER_CRITICAL_ISR(&irqLock);
    ++irq.count;
    irq.timestampUs = nowUs;
    portEXIT_CRITICAL_ISR(&irqLock);
}

DataReady snapshotDataReady()
{
    // Copy the timestamp and edge count together across ESP32 cores.
    portENTER_CRITICAL(&irqLock);
    const DataReady snapshot{irq.count, irq.timestampUs};
    portEXIT_CRITICAL(&irqLock);
    return snapshot;
}

bool ok(const char* operation, int8_t status)
{
    if (status == BMM350_OK)
    {
        return true;
    }
    Serial.printf("%s failed (%d)\n", operation, status);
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

    if (!Wire.begin())
    {
        Serial.println("I2C setup failed.");
        return;
    }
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
    Serial.printf("chip=0x%02X odr=0x%02X averaging=0x%02X\n", sensor.chipId(), rate, averaging);

    // Attach the host interrupt before enabling the sensor's latched output.
    pinMode(kDataReadyPin, INPUT);
    attachInterrupt(digitalPinToInterrupt(kDataReadyPin), onDataReady, RISING);
    ready = ok("Enable data-ready output", sensor.setDataReadyOutput(true));
    if (!ready)
    {
        detachInterrupt(digitalPinToInterrupt(kDataReadyPin));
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
            Serial.printf("%lu,%.2f,%.2f,%.2f,%.2f\n", static_cast<unsigned long>(timestampUs),
                          sample.x_uT, sample.y_uT, sample.z_uT, sample.temperature_C);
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
        Serial.printf("status samples=%lu rate_hz=%.1f edges=%lu coalesced_edges=%lu errors=%lu last_error=%d\n",
                      static_cast<unsigned long>(samples), (samples - previousSamples) * 1000.0 / elapsedMs,
                      static_cast<unsigned long>(edgeCount), static_cast<unsigned long>(coalescedEdges),
                      static_cast<unsigned long>(errors), lastError);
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

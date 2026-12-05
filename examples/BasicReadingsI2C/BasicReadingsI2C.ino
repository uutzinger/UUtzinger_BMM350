// Poll BMM350 at its default address and report readings at 115200 baud.
#include <Wire.h>
#include <UUtzinger_BMM350.h>

UUtzinger_BMM350 magnetometer;
bool ready = false;

void setup()
{
    Serial.begin(115200);
    // The sketch owns the bus and selects the bus speed before initializing the sensor.
    Wire.begin();
    Wire.setClock(100000);
    const int8_t status = magnetometer.begin(Wire);
    ready = status == BMM350_OK;
    if (!ready)
    {
        Serial.print("BMM350 setup error: ");
        Serial.println(status);
    }
}

void loop()
{
    if (!ready)
    {
        delay(1000);
        return;
    }
    // readSample() checks data-ready before reading compensated field and temperature.
    UUtzinger_BMM350::Sample sample{};
    const int8_t status = magnetometer.readSample(sample);
    if (status == BMM350_OK)
    {
        Serial.printf("x=%.2f uT y=%.2f uT z=%.2f uT die_temp=%.2f C\n",
                      sample.x_uT, sample.y_uT, sample.z_uT, sample.temperature_C);
    }
    else if (status != UUtzinger_BMM350::kNoNewData)
    {
        Serial.print("BMM350 read error: ");
        Serial.println(status);
    }
    delay(5);
}

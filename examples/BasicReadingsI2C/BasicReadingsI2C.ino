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
        Serial.print("x=");
        Serial.print(sample.x_uT, 2);
        Serial.print(" uT y=");
        Serial.print(sample.y_uT, 2);
        Serial.print(" uT z=");
        Serial.print(sample.z_uT, 2);
        Serial.print(" uT die_temp=");
        Serial.print(sample.temperature_C, 2);
        Serial.println(" C");
    }
    else if (status != UUtzinger_BMM350::kNoNewData)
    {
        Serial.print("BMM350 read error: ");
        Serial.println(status);
    }
    delay(5);
}

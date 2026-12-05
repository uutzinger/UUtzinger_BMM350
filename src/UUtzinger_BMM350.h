#pragma once

#include <Wire.h>
#include "bosch_bmm350/bmm350.h"

class UUtzinger_BMM350
{
public:
    struct Sample
    {
        float x_uT;
        float y_uT;
        float z_uT;
        float temperature_C;
    };

    static constexpr int8_t kNoNewData = 1;
    static constexpr int8_t kNotInitialized = -100;

    UUtzinger_BMM350() = default;
    UUtzinger_BMM350(const UUtzinger_BMM350&) = delete;
    UUtzinger_BMM350& operator=(const UUtzinger_BMM350&) = delete;

    // The caller configures Wire, owns the bus, and serializes access.
    int8_t begin(TwoWire& wire, uint8_t address = BMM350_I2C_ADSEL_SET_LOW);
    // Rerun Bosch initialization and magnetic reset, then restore the last settings.
    int8_t reset();
    int8_t setSampling(bmm350_data_rates rate, bmm350_performance_parameters averaging);
    int8_t getSampling(bmm350_data_rates& rate, bmm350_performance_parameters& averaging);

    // Map the latched, active-high, push-pull data-ready signal to INT.
    // The status bit remains enabled for polling when the pin is unmapped.
    int8_t setDataReadyOutput(bool enabled);
    uint8_t chipId() const { return device_.chip_id; }

    // Reading the latched status acknowledges data-ready. Only a successful
    // compensated transfer writes the output. kNoNewData is safe to retry, but
    // a bus error after the status read loses that sample: the flag is already
    // cleared, so the next sample arrives at the normal output rate.
    int8_t readSample(Sample& sample);

private:
    int8_t configureSampling(bmm350_data_rates rate, bmm350_performance_parameters averaging);
    int8_t configureDataReadyOutput(bool enabled);
    bool canTransfer() const;
    BMM350_INTF_RET_TYPE transferFailure();
    static BMM350_INTF_RET_TYPE readRegisters(uint8_t reg, uint8_t* data, uint32_t length, void* context);
    static BMM350_INTF_RET_TYPE writeRegisters(uint8_t reg, const uint8_t* data, uint32_t length, void* context);
    static void delayUs(uint32_t period, void* context);

    TwoWire* wire_ = nullptr;
    uint8_t address_ = BMM350_I2C_ADSEL_SET_LOW;
    bmm350_dev device_{};
    bmm350_data_rates rate_ = BMM350_DATA_RATE_25HZ;
    bmm350_performance_parameters averaging_ = BMM350_AVERAGING_4;
    bool interruptOutput_ = false;
    bool ready_ = false;
    bool initializing_ = false;
    bool initializationIoFailed_ = false;
    unsigned long initializationStartMs_ = 0;
};

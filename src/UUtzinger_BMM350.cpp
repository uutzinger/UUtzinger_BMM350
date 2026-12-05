#include "UUtzinger_BMM350.h"

#include <Arduino.h>

namespace
{
constexpr unsigned long kInitializationTimeoutMs = 1000;
}

int8_t UUtzinger_BMM350::begin(TwoWire& wire, uint8_t address)
{
    if (address != BMM350_I2C_ADSEL_SET_LOW && address != BMM350_I2C_ADSEL_SET_HIGH)
    {
        return BMM350_E_INVALID_INPUT;
    }

    wire_ = &wire;
    address_ = address;
    return reset();
}

int8_t UUtzinger_BMM350::reset()
{
    if (wire_ == nullptr)
    {
        return kNotInitialized;
    }

    ready_ = false;
    device_ = {};
    device_.intf_ptr = this;
    device_.read = readRegisters;
    device_.write = writeRegisters;
    device_.delay_us = delayUs;

    initializationStartMs_ = millis();
    initializationIoFailed_ = false;
    initializing_ = true;
    const int8_t initializationResult = bmm350_init(&device_);
    initializing_ = false;
    int8_t result = initializationIoFailed_ ? BMM350_E_COM_FAIL : initializationResult;
    if (result == BMM350_OK)
    {
        result = configureDataReadyOutput(interruptOutput_);
    }
    if (result == BMM350_OK)
    {
        result = bmm350_enable_interrupt(BMM350_ENABLE_INTERRUPT, &device_);
    }
    if (result == BMM350_OK)
    {
        result = configureSampling(rate_, averaging_);
    }

    ready_ = result == BMM350_OK;
    return result;
}

int8_t UUtzinger_BMM350::setSampling(bmm350_data_rates rate, bmm350_performance_parameters averaging)
{
    if (!ready_)
    {
        return kNotInitialized;
    }
    // Use only defined ODRs and averaging values. Bosch reduces averaging for
    // high ODRs when necessary. getSampling() reports the effective setting.
    if (rate < BMM350_DATA_RATE_400HZ || rate > BMM350_DATA_RATE_1_5625HZ ||
        averaging < BMM350_NO_AVERAGING || averaging > BMM350_AVERAGING_8)
    {
        return BMM350_E_INVALID_INPUT;
    }

    int8_t result = bmm350_set_powermode(BMM350_SUSPEND_MODE, &device_);
    if (result == BMM350_OK)
    {
        result = configureSampling(rate, averaging);
    }
    if (result == BMM350_OK)
    {
        rate_ = rate;
        averaging_ = averaging;
    }
    else
    {
        // A failed reconfiguration can leave the device in suspend. Try to
        // restore the previous settings; only if that also fails does the
        // driver need reset().
        ready_ = configureSampling(rate_, averaging_) == BMM350_OK;
    }
    return result;
}

int8_t UUtzinger_BMM350::getSampling(bmm350_data_rates& rate, bmm350_performance_parameters& averaging)
{
    if (!ready_)
    {
        return kNotInitialized;
    }
    uint8_t setting = 0;
    const int8_t result = bmm350_get_regs(BMM350_REG_PMU_CMD_AGGR_SET, &setting, 1, &device_);
    if (result == BMM350_OK)
    {
        rate = static_cast<bmm350_data_rates>(setting & BMM350_ODR_MSK);
        averaging = static_cast<bmm350_performance_parameters>(BMM350_GET_BITS(setting, BMM350_AVG));
    }
    return result;
}

int8_t UUtzinger_BMM350::setDataReadyOutput(bool enabled)
{
    if (!ready_)
    {
        return kNotInitialized;
    }
    const int8_t result = configureDataReadyOutput(enabled);
    if (result == BMM350_OK)
    {
        interruptOutput_ = enabled;
    }
    return result;
}

int8_t UUtzinger_BMM350::readSample(Sample& sample)
{
    if (!ready_)
    {
        return kNotInitialized;
    }
    uint8_t pending = 0;
    const int8_t status = bmm350_get_interrupt_status(&pending, &device_);
    if (status != BMM350_OK)
    {
        return status;
    }
    if (pending == 0)
    {
        return kNoNewData;
    }

    bmm350_mag_temp_data reading{};
    const int8_t result = bmm350_get_compensated_mag_xyz_temp_data(&reading, &device_);
    if (result == BMM350_OK)
    {
        sample = {reading.x, reading.y, reading.z, reading.temperature};
    }
    return result;
}

int8_t UUtzinger_BMM350::configureSampling(bmm350_data_rates rate, bmm350_performance_parameters averaging)
{
    const int8_t result = bmm350_set_odr_performance(rate, averaging, &device_);
    return result == BMM350_OK ? bmm350_set_powermode(BMM350_NORMAL_MODE, &device_) : result;
}

int8_t UUtzinger_BMM350::configureDataReadyOutput(bool enabled)
{
    return bmm350_configure_interrupt(BMM350_LATCHED, BMM350_ACTIVE_HIGH, BMM350_INTR_PUSH_PULL,
                                      enabled ? BMM350_MAP_TO_PIN : BMM350_UNMAP_FROM_PIN, &device_);
}

bool UUtzinger_BMM350::canTransfer() const
{
    // Bosch polls OTP readiness without a deadline and can continue after
    // an early OTP I²C failure. Reject further boot transactions in either case.
    return !initializing_ || (!initializationIoFailed_ &&
                              millis() - initializationStartMs_ < kInitializationTimeoutMs);
}

BMM350_INTF_RET_TYPE UUtzinger_BMM350::transferFailure()
{
    if (initializing_)
    {
        initializationIoFailed_ = true;
    }
    return BMM350_E_COM_FAIL;
}

BMM350_INTF_RET_TYPE UUtzinger_BMM350::readRegisters(uint8_t reg, uint8_t* data, uint32_t length, void* context)
{
    auto& sensor = *static_cast<UUtzinger_BMM350*>(context);
    TwoWire& wire = *sensor.wire_;
    if (!sensor.canTransfer() || length == 0 || length > UINT8_MAX)
    {
        return sensor.transferFailure();
    }

    wire.beginTransmission(sensor.address_);
    if (wire.write(reg) != 1)
    {
        wire.endTransmission();
        return sensor.transferFailure();
    }
    if (wire.endTransmission(false) != 0 ||
        wire.requestFrom(sensor.address_, static_cast<uint8_t>(length)) != length)
    {
        return sensor.transferFailure();
    }

    // Bosch's callback length includes the two I²C dummy bytes.
    for (uint32_t i = 0; i < length; ++i)
    {
        const int value = wire.read();
        if (value < 0)
        {
            return sensor.transferFailure();
        }
        data[i] = static_cast<uint8_t>(value);
    }
    return BMM350_INTF_RET_SUCCESS;
}

BMM350_INTF_RET_TYPE UUtzinger_BMM350::writeRegisters(uint8_t reg, const uint8_t* data, uint32_t length, void* context)
{
    auto& sensor = *static_cast<UUtzinger_BMM350*>(context);
    TwoWire& wire = *sensor.wire_;
    if (!sensor.canTransfer())
    {
        return sensor.transferFailure();
    }
    wire.beginTransmission(sensor.address_);
    const bool complete = wire.write(reg) == 1 && wire.write(data, length) == length;
    const uint8_t status = wire.endTransmission();
    return complete && status == 0 ? BMM350_INTF_RET_SUCCESS : sensor.transferFailure();
}

void UUtzinger_BMM350::delayUs(uint32_t period, void*)
{
    // Bosch specifies minimum delays. delay() may return up to one tick early,
    // so sleep for the whole milliseconds and then spin for any remainder.
    const uint32_t startUs = micros();
    if (period >= 1000)
    {
        delay(period / 1000);
    }
    while (micros() - startUs < period)
    {
        delayMicroseconds(1);
    }
}

#pragma once
#include <stdint.h>

namespace I2cPins
{
constexpr uint8_t Sda = 21;
constexpr uint8_t Scl = 22;
}

bool I2c_Begin();
bool I2c_Restart();
bool I2c_Probe(uint8_t address);

class I2cGuard
{
public:
    I2cGuard();
    ~I2cGuard();
    explicit operator bool() const { return held; }
    I2cGuard(const I2cGuard &) = delete;
    I2cGuard &operator=(const I2cGuard &) = delete;
private:
    bool held;
};

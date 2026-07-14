#pragma once

#include <platform/ESP32/ConfigurationManagerImpl.h>
#include <platform/ESP32/ESP32Config.h>
#include <platform/internal/GenericDeviceInstanceInfoProvider.h>

class MinimatterDeviceIdentityProvider final
    : public chip::DeviceLayer::Internal::GenericDeviceInstanceInfoProvider<chip::DeviceLayer::Internal::ESP32Config> {
public:
    MinimatterDeviceIdentityProvider();

    CHIP_ERROR GetVendorName(char *buf, size_t bufSize) override;
    CHIP_ERROR GetProductName(char *buf, size_t bufSize) override;
    CHIP_ERROR GetHardwareVersionString(char *buf, size_t bufSize) override;
    CHIP_ERROR GetPartNumber(char *buf, size_t bufSize) override;
    CHIP_ERROR GetProductLabel(char *buf, size_t bufSize) override;

private:
    static CHIP_ERROR copy_string(char *buf, size_t bufSize, const char *value);
};

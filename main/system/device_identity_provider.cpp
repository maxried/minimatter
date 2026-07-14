#include "device_identity_provider.h"

#include <cstring>

#include <lib/core/CHIPError.h>
#include <lib/support/CodeUtils.h>
#include <platform/internal/GenericDeviceInstanceInfoProvider.ipp>

using chip::DeviceLayer::ConfigurationManagerImpl;
using chip::DeviceLayer::Internal::ESP32Config;
using chip::DeviceLayer::Internal::GenericDeviceInstanceInfoProvider;

static constexpr const char *kVendorName = "minimatter";
static constexpr const char *kProductName = "M5NanoH2 ENV-III";
static constexpr const char *kHardwareVersionString = "M5Stack NanoH2";
static constexpr const char *kPartNumber = "M5NanoH2-ENVIII";
static constexpr const char *kProductLabel = "minimatter ENV-III";

MinimatterDeviceIdentityProvider::MinimatterDeviceIdentityProvider()
    : GenericDeviceInstanceInfoProvider<ESP32Config>(ConfigurationManagerImpl::GetDefaultInstance())
{
}

CHIP_ERROR MinimatterDeviceIdentityProvider::copy_string(char *buf, size_t bufSize, const char *value)
{
    size_t length = std::strlen(value) + 1;
    VerifyOrReturnError(bufSize >= length, CHIP_ERROR_BUFFER_TOO_SMALL);
    std::memcpy(buf, value, length);
    return CHIP_NO_ERROR;
}

CHIP_ERROR MinimatterDeviceIdentityProvider::GetVendorName(char *buf, size_t bufSize)
{
    return copy_string(buf, bufSize, kVendorName);
}

CHIP_ERROR MinimatterDeviceIdentityProvider::GetProductName(char *buf, size_t bufSize)
{
    return copy_string(buf, bufSize, kProductName);
}

CHIP_ERROR MinimatterDeviceIdentityProvider::GetHardwareVersionString(char *buf, size_t bufSize)
{
    return copy_string(buf, bufSize, kHardwareVersionString);
}

CHIP_ERROR MinimatterDeviceIdentityProvider::GetPartNumber(char *buf, size_t bufSize)
{
    return copy_string(buf, bufSize, kPartNumber);
}

CHIP_ERROR MinimatterDeviceIdentityProvider::GetProductLabel(char *buf, size_t bufSize)
{
    return copy_string(buf, bufSize, kProductLabel);
}

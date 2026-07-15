#include "commissioning_status_reporter.h"

#include <app/server/CommissioningWindowManager.h>
#include <app/server/Server.h>
#include <esp_log.h>
#include <setup_payload/ManualSetupPayloadGenerator.h>
#include <setup_payload/SetupPayload.h>

static const char *TAG = "commission";

void CommissioningStatusReporter::log_status(const char *reason)
{
    auto &server = chip::Server::GetInstance();
    auto &commissioning = server.GetCommissioningWindowManager();
    log_status(reason, commissioning.IsCommissioningWindowOpen());
}

void CommissioningStatusReporter::log_status(const char *reason, bool setup_window_open)
{
    auto &server = chip::Server::GetInstance();
    auto fabric_count = server.GetFabricTable().FabricCount();

    ESP_LOGI(TAG, "Commissioning status (%s): fabrics=%u, setup_window_open=%s",
             reason, static_cast<unsigned>(fabric_count), setup_window_open ? "yes" : "no");

    if (!setup_window_open) {
        ESP_LOGI(TAG, "%s; no commissioning window open; no setup code is currently usable",
                 fabric_count == 0 ? "Not commissioned" : "Commissioned");
        return;
    }

    chip::SetupPayload payload;
    payload.version = 0;
    payload.setUpPINCode = CHIP_DEVICE_CONFIG_USE_TEST_SETUP_PIN_CODE;
    payload.discriminator.SetLongValue(CHIP_DEVICE_CONFIG_USE_TEST_SETUP_DISCRIMINATOR);
    payload.rendezvousInformation.SetValue(chip::RendezvousInformationFlag::kBLE);
    payload.commissioningFlow = chip::CommissioningFlow::kStandard;

    std::string manual_code;
    CHIP_ERROR err = chip::ManualSetupPayloadGenerator(payload).payloadDecimalStringRepresentation(manual_code);
    if (err == CHIP_NO_ERROR) {
        ESP_LOGI(TAG, "Commissioning window open; active discriminator: %u; manual setup code: %s",
                 CHIP_DEVICE_CONFIG_USE_TEST_SETUP_DISCRIMINATOR, manual_code.c_str());
    } else {
        ESP_LOGE(TAG, "Commissioning window open, but manual setup code generation failed: %" CHIP_ERROR_FORMAT,
                 err.Format());
    }
}

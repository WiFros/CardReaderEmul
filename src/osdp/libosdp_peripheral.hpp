#pragma once

#include "osdp/i_osdp_peripheral.hpp"
#include "serial/i_serial_transport.hpp"

#include <memory>

namespace reader_emulator::osdp {

class LibOsdpPeripheral final : public IOsdpPeripheral {
public:
    explicit LibOsdpPeripheral(serial::ISerialTransport& transport);
    ~LibOsdpPeripheral() override;

    LibOsdpPeripheral(const LibOsdpPeripheral&) = delete;
    LibOsdpPeripheral& operator=(const LibOsdpPeripheral&) = delete;

    bool start(const PeripheralConfig& config) override;
    void refresh() override;
    void stop() override;
    [[nodiscard]] bool isRunning() const override;
    [[nodiscard]] bool isControllerOnline() const override;
    bool submitCredential(
        const credential::Credential& credential) override;
    void setTrafficHandler(TrafficHandler handler) override;
    void setErrorHandler(ErrorHandler handler) override;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace reader_emulator::osdp

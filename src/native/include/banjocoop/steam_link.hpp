/* Steamworks (AppID 480 / Spacewar) transport backend implementing bcnet::Link.
 *
 * Loads steam_api64.dll (Windows) / libsteam_api.so (Linux) dynamically via Valve's flat C API
 * so no Steamworks SDK headers or import libs are required at build time.
 *
 * Host creates a Friends-only Steam Lobby and sets Rich Presence; clients either join a specific
 * lobby ID or auto-discover a Steam friend currently hosting. Packets ride SteamNetworkingMessages
 * over Valve's relay network (SDR) with unreliable channel 0 and reliable channel 1.
 */

#ifndef BANJOCOOP_STEAM_LINK_HPP
#define BANJOCOOP_STEAM_LINK_HPP

#include "banjocoop/link.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bcnet {

class SteamLink final : public Link {
public:
    SteamLink();
    ~SteamLink() override;

    bool listen(uint16_t port, uint32_t max_peers, std::string& error) override;
    bool connect(const std::string& target, std::string& error) override;
    void service(int timeout_ms, std::vector<LinkEvent>& out) override;
    void send(uint32_t peer, uint8_t channel, bool reliable,
              const uint8_t* data, size_t len) override;
    void flush() override;
    void disconnect(uint32_t peer) override;
    uint32_t ping_ms() const override;
    void close() override;

    /* Returns the current Steam lobby ID as a decimal string once created/joined, or empty. */
    std::string lobby_id() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace bcnet

#endif

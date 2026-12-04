#include "banjocoop/steam_link.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <unordered_map>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define STEAM_CALL __cdecl
#else
#include <dlfcn.h>
#define STEAM_CALL
#endif

namespace bcnet {

namespace {

constexpr int32_t kCbLobbyJoinRequested = 333;
constexpr int32_t kCbLobbyEnter = 504;
constexpr int32_t kCbLobbyChatUpdate = 506;
constexpr int32_t kCbLobbyCreated = 513;
constexpr int32_t kCbCallCompleted = 703;
constexpr int32_t kCbSessionRequest = 1251;
constexpr int32_t kCbSessionFailed = 1252;

constexpr int kSendUnreliableNoDelay = 5; /* Unreliable (0) | NoNagle (1) | NoDelay (4) */
constexpr int kSendReliable = 8;
constexpr size_t kIdentSize = 160; /* opaque SteamNetworkingIdentity (real size 136) */

struct CallbackMsg {
    int32_t user;
    int32_t callback;
    uint8_t* param;
    int32_t param_size;
};

#ifdef _WIN32
#pragma pack(push, 8)
#else
#pragma pack(push, 4)
#endif
struct APICallCompleted {
    uint64_t call;
    int32_t callback;
    uint32_t param_size;
};
struct LobbyCreated {
    int32_t result;
    uint64_t lobby;
};
struct LobbyEnter {
    uint64_t lobby;
    uint32_t perms;
    bool locked;
    uint32_t response;
};
struct LobbyChatUpdate {
    uint64_t lobby;
    uint64_t user_changed;
    uint64_t making_change;
    uint32_t state;
};
struct FriendGameInfo {
    uint64_t game_id;
    uint32_t ip;
    uint16_t port;
    uint16_t query_port;
    uint64_t lobby;
};
#pragma pack(pop)

struct MsgHead {
    void* data;
    int size;
    uint32_t conn;
};

struct SteamApi {
#ifdef _WIN32
    HMODULE lib = nullptr;
#else
    void* lib = nullptr;
#endif
    bool(STEAM_CALL* IsSteamRunning)(void) = nullptr;
    int(STEAM_CALL* InitFlat)(char* err) = nullptr;
    void(STEAM_CALL* Shutdown)(void) = nullptr;
    int32_t(STEAM_CALL* GetHSteamPipe)(void) = nullptr;
    void(STEAM_CALL* DispatchInit)(void) = nullptr;
    void(STEAM_CALL* RunFrame)(int32_t) = nullptr;
    bool(STEAM_CALL* GetNextCallback)(int32_t, CallbackMsg*) = nullptr;
    void(STEAM_CALL* FreeLastCallback)(int32_t) = nullptr;
    bool(STEAM_CALL* GetAPICallResult)(int32_t, uint64_t, void*, int, int, bool*) = nullptr;
    void*(STEAM_CALL* User)(void) = nullptr;
    void*(STEAM_CALL* Matchmaking)(void) = nullptr;
    void*(STEAM_CALL* Friends)(void) = nullptr;
    void*(STEAM_CALL* Messages)(void) = nullptr;
    void*(STEAM_CALL* Utils)(void) = nullptr;
    uint64_t(STEAM_CALL* GetSteamID)(void*) = nullptr;
    uint64_t(STEAM_CALL* CreateLobby)(void*, int, int) = nullptr;
    uint64_t(STEAM_CALL* JoinLobby)(void*, uint64_t) = nullptr;
    void(STEAM_CALL* LeaveLobby)(void*, uint64_t) = nullptr;
    bool(STEAM_CALL* SetLobbyData)(void*, uint64_t, const char*, const char*) = nullptr;
    const char*(STEAM_CALL* GetLobbyData)(void*, uint64_t, const char*) = nullptr;
    uint64_t(STEAM_CALL* GetLobbyOwner)(void*, uint64_t) = nullptr;
    bool(STEAM_CALL* SetRichPresence)(void*, const char*, const char*) = nullptr;
    int(STEAM_CALL* GetFriendCount)(void*, int) = nullptr;
    uint64_t(STEAM_CALL* GetFriendByIndex)(void*, int, int) = nullptr;
    bool(STEAM_CALL* GetFriendGamePlayed)(void*, uint64_t, FriendGameInfo*) = nullptr;
    void(STEAM_CALL* IdentSet)(void*, uint64_t) = nullptr;
    uint64_t(STEAM_CALL* IdentGet)(const void*) = nullptr;
    int(STEAM_CALL* SendMessageToUser)(void*, const void*, const void*, uint32_t, int, int) = nullptr;
    int(STEAM_CALL* ReceiveMessages)(void*, int, void**, int) = nullptr;
    bool(STEAM_CALL* AcceptSession)(void*, const void*) = nullptr;
    bool(STEAM_CALL* CloseSession)(void*, const void*) = nullptr;
    void(STEAM_CALL* MessageRelease)(void*) = nullptr;
    void(STEAM_CALL* InitRelay)(void*) = nullptr;
};

void ensure_steam_appid_file() {
    FILE* f = std::fopen("steam_appid.txt", "r");
    if (f) {
        std::fclose(f);
        return;
    }
    f = std::fopen("steam_appid.txt", "w");
    if (f) {
        std::fputs("480", f);
        std::fclose(f);
    }
}

#ifdef _WIN32
std::string module_dir() {
    char buf[MAX_PATH] = {};
    HMODULE self = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&module_dir), &self)) {
        GetModuleFileNameA(self, buf, MAX_PATH);
        char* slash = std::strrchr(buf, '\\');
        if (slash) {
            *slash = '\0';
        }
    }
    return std::string(buf);
}
#endif

} // namespace

struct SteamLink::Impl {
    SteamApi s;
    bool initialized = false;
    bool is_host = false;
    int32_t pipe = 0;
    void* user = nullptr;
    void* mm = nullptr;
    void* friends = nullptr;
    void* msgs = nullptr;
    void* utils = nullptr;
    uint64_t me = 0;

    mutable std::mutex mu;
    uint64_t lobby_id = 0;
    uint64_t pending_call = 0;
    bool want_auto_join = false;
    bool join_issued = false;
    std::chrono::steady_clock::time_point last_friend_scan{};

    uint32_t next_peer_id = 1;
    std::unordered_map<uint64_t, uint32_t> steam_to_peer;
    std::unordered_map<uint32_t, uint64_t> peer_to_steam;

    bool init_steam(std::string& error) {
        if (initialized) {
            return true;
        }
        ensure_steam_appid_file();

#ifdef _WIN32
        std::string dir = module_dir();
        if (!dir.empty()) {
            std::string dll_path = dir + "\\steam_api64.dll";
            s.lib = LoadLibraryA(dll_path.c_str());
        }
        if (!s.lib) {
            s.lib = LoadLibraryA("steam_api64.dll");
        }
        if (!s.lib) {
            error = "steam_api64.dll not found next to banjocoop_net.dll";
            return false;
        }
        auto sym = [&](const char* name) -> FARPROC { return GetProcAddress(s.lib, name); };
#else
        s.lib = dlopen("libsteam_api.so", RTLD_NOW | RTLD_GLOBAL);
        if (!s.lib) {
            error = "libsteam_api.so not found";
            return false;
        }
        auto sym = [&](const char* name) -> void* { return dlsym(s.lib, name); };
#endif

        auto load = [&](auto& fn, const char* name) -> bool {
            fn = reinterpret_cast<std::decay_t<decltype(fn)>>(sym(name));
            if (!fn) {
                error = std::string("steam_api missing symbol: ") + name;
                return false;
            }
            return true;
        };

        if (!load(s.IsSteamRunning, "SteamAPI_IsSteamRunning") ||
            !load(s.InitFlat, "SteamAPI_InitFlat") ||
            !load(s.Shutdown, "SteamAPI_Shutdown") ||
            !load(s.GetHSteamPipe, "SteamAPI_GetHSteamPipe") ||
            !load(s.DispatchInit, "SteamAPI_ManualDispatch_Init") ||
            !load(s.RunFrame, "SteamAPI_ManualDispatch_RunFrame") ||
            !load(s.GetNextCallback, "SteamAPI_ManualDispatch_GetNextCallback") ||
            !load(s.FreeLastCallback, "SteamAPI_ManualDispatch_FreeLastCallback") ||
            !load(s.GetAPICallResult, "SteamAPI_ManualDispatch_GetAPICallResult") ||
            !load(s.User, "SteamAPI_SteamUser_v023") ||
            !load(s.Matchmaking, "SteamAPI_SteamMatchmaking_v009") ||
            !load(s.Friends, "SteamAPI_SteamFriends_v018") ||
            !load(s.Messages, "SteamAPI_SteamNetworkingMessages_SteamAPI_v002") ||
            !load(s.Utils, "SteamAPI_SteamNetworkingUtils_SteamAPI_v004") ||
            !load(s.GetSteamID, "SteamAPI_ISteamUser_GetSteamID") ||
            !load(s.CreateLobby, "SteamAPI_ISteamMatchmaking_CreateLobby") ||
            !load(s.JoinLobby, "SteamAPI_ISteamMatchmaking_JoinLobby") ||
            !load(s.LeaveLobby, "SteamAPI_ISteamMatchmaking_LeaveLobby") ||
            !load(s.SetLobbyData, "SteamAPI_ISteamMatchmaking_SetLobbyData") ||
            !load(s.GetLobbyData, "SteamAPI_ISteamMatchmaking_GetLobbyData") ||
            !load(s.GetLobbyOwner, "SteamAPI_ISteamMatchmaking_GetLobbyOwner") ||
            !load(s.SetRichPresence, "SteamAPI_ISteamFriends_SetRichPresence") ||
            !load(s.GetFriendCount, "SteamAPI_ISteamFriends_GetFriendCount") ||
            !load(s.GetFriendByIndex, "SteamAPI_ISteamFriends_GetFriendByIndex") ||
            !load(s.GetFriendGamePlayed, "SteamAPI_ISteamFriends_GetFriendGamePlayed") ||
            !load(s.IdentSet, "SteamAPI_SteamNetworkingIdentity_SetSteamID64") ||
            !load(s.IdentGet, "SteamAPI_SteamNetworkingIdentity_GetSteamID64") ||
            !load(s.SendMessageToUser, "SteamAPI_ISteamNetworkingMessages_SendMessageToUser") ||
            !load(s.ReceiveMessages, "SteamAPI_ISteamNetworkingMessages_ReceiveMessagesOnChannel") ||
            !load(s.AcceptSession, "SteamAPI_ISteamNetworkingMessages_AcceptSessionWithUser") ||
            !load(s.CloseSession, "SteamAPI_ISteamNetworkingMessages_CloseSessionWithUser") ||
            !load(s.MessageRelease, "SteamAPI_SteamNetworkingMessage_t_Release")) {
            return false;
        }
        s.InitRelay = reinterpret_cast<decltype(s.InitRelay)>(
            sym("SteamAPI_ISteamNetworkingUtils_InitRelayNetworkAccess"));

        char err[1024] = {};
        int rc = s.InitFlat(err);
        if (rc != 0) {
            if (!s.IsSteamRunning()) {
                error = "Steam is not running. Start Steam, log in, and try again.";
            } else {
                error = std::string("SteamAPI_InitFlat failed: ") + err;
            }
            return false;
        }

        s.DispatchInit();
        pipe = s.GetHSteamPipe();
        user = s.User();
        mm = s.Matchmaking();
        friends = s.Friends();
        msgs = s.Messages();
        utils = s.Utils();
        if (!user || !mm || !friends || !msgs || !utils) {
            error = "Failed to acquire Steam interfaces";
            return false;
        }
        me = s.GetSteamID(user);
        if (s.InitRelay) {
            s.InitRelay(utils);
        }
        initialized = true;
        return true;
    }

    uint32_t get_or_add_peer(uint64_t steam_id, bool& added) {
        auto it = steam_to_peer.find(steam_id);
        if (it != steam_to_peer.end()) {
            added = false;
            return it->second;
        }
        uint32_t id = next_peer_id++;
        steam_to_peer[steam_id] = id;
        peer_to_steam[id] = steam_id;
        added = true;
        return id;
    }

    void try_auto_join_friend() {
        auto now = std::chrono::steady_clock::now();
        if (now - last_friend_scan < std::chrono::seconds(1)) {
            return;
        }
        last_friend_scan = now;

        int n = s.GetFriendCount(friends, 4 /* k_EFriendFlagImmediate */);
        for (int i = 0; i < n; i++) {
            uint64_t fid = s.GetFriendByIndex(friends, i, 4);
            FriendGameInfo info{};
            if (s.GetFriendGamePlayed(friends, fid, &info) && info.lobby != 0) {
                uint64_t app_id = info.game_id & 0xFFFFFFu;
                if (app_id == 480u) {
                    std::printf("[banjocoop] steam: joining friend's lobby %llu\n",
                                static_cast<unsigned long long>(info.lobby));
                    std::fflush(stdout);
                    pending_call = s.JoinLobby(mm, info.lobby);
                    join_issued = true;
                    want_auto_join = false;
                    return;
                }
            }
        }
    }
};

SteamLink::SteamLink() : impl_(std::make_unique<Impl>()) {}

SteamLink::~SteamLink() {
    close();
}

bool SteamLink::listen(uint16_t port, uint32_t max_peers, std::string& error) {
    (void)port;
    if (!impl_->init_steam(error)) {
        return false;
    }
    impl_->is_host = true;
    impl_->pending_call = impl_->s.CreateLobby(impl_->mm, 1 /* FriendsOnly */,
                                               static_cast<int>(max_peers + 1));
    std::printf("[banjocoop] steam: creating friends-only lobby...\n");
    std::fflush(stdout);
    return true;
}

bool SteamLink::connect(const std::string& target, std::string& error) {
    if (!impl_->init_steam(error)) {
        return false;
    }
    impl_->is_host = false;

    uint64_t explicit_lobby = 0;
    if (!target.empty() && target != "auto" && target != "127.0.0.1") {
        char* end = nullptr;
        unsigned long long parsed = std::strtoull(target.c_str(), &end, 10);
        if (end && *end == '\0' && parsed != 0) {
            explicit_lobby = static_cast<uint64_t>(parsed);
        }
    }

    if (explicit_lobby != 0) {
        std::printf("[banjocoop] steam: joining lobby %llu\n",
                    static_cast<unsigned long long>(explicit_lobby));
        std::fflush(stdout);
        impl_->pending_call = impl_->s.JoinLobby(impl_->mm, explicit_lobby);
        impl_->join_issued = true;
        impl_->want_auto_join = false;
    } else {
        std::printf("[banjocoop] steam: searching Steam friends for a host...\n");
        std::fflush(stdout);
        impl_->want_auto_join = true;
        impl_->join_issued = false;
    }
    return true;
}

void SteamLink::service(int timeout_ms, std::vector<LinkEvent>& out) {
    if (!impl_->initialized) {
        std::this_thread::sleep_for(std::chrono::milliseconds(timeout_ms));
        return;
    }

    if (!impl_->is_host && impl_->want_auto_join && !impl_->join_issued) {
        impl_->try_auto_join_friend();
    }

    impl_->s.RunFrame(impl_->pipe);

    CallbackMsg cb{};
    while (impl_->s.GetNextCallback(impl_->pipe, &cb)) {
        if (cb.callback == kCbCallCompleted && cb.param &&
            cb.param_size >= static_cast<int32_t>(sizeof(APICallCompleted))) {
            auto* comp = reinterpret_cast<const APICallCompleted*>(cb.param);
            if (comp->callback == kCbLobbyCreated) {
                LobbyCreated lc{};
                bool failed = false;
                if (impl_->s.GetAPICallResult(impl_->pipe, comp->call, &lc, sizeof(lc),
                                              kCbLobbyCreated, &failed) &&
                    !failed && lc.result == 1) {
                    {
                        std::lock_guard<std::mutex> lock(impl_->mu);
                        impl_->lobby_id = lc.lobby;
                    }
                    impl_->s.SetLobbyData(impl_->mm, lc.lobby, "banjocoop", "1");
                    char connect_str[64];
                    std::snprintf(connect_str, sizeof(connect_str), "+connect_lobby %llu",
                                  static_cast<unsigned long long>(lc.lobby));
                    impl_->s.SetRichPresence(impl_->friends, "connect", connect_str);
                    std::printf("[banjocoop] steam lobby ready (id: %llu)\n",
                                static_cast<unsigned long long>(lc.lobby));
                    std::fflush(stdout);
                }
            } else if (comp->callback == kCbLobbyEnter) {
                LobbyEnter le{};
                bool failed = false;
                if (impl_->s.GetAPICallResult(impl_->pipe, comp->call, &le, sizeof(le),
                                              kCbLobbyEnter, &failed) &&
                    !failed && le.response == 1) {
                    {
                        std::lock_guard<std::mutex> lock(impl_->mu);
                        impl_->lobby_id = le.lobby;
                    }
                    uint64_t owner = impl_->s.GetLobbyOwner(impl_->mm, le.lobby);
                    if (owner != 0 && owner != impl_->me) {
                        bool added = false;
                        uint32_t peer = impl_->get_or_add_peer(owner, added);
                        if (added) {
                            LinkEvent ev;
                            ev.type = LinkEvent::Type::Connect;
                            ev.peer = peer;
                            out.push_back(std::move(ev));
                        }
                    }
                }
            }
        } else if (cb.callback == kCbLobbyEnter && cb.param &&
                   cb.param_size >= static_cast<int32_t>(sizeof(LobbyEnter))) {
            auto* le = reinterpret_cast<const LobbyEnter*>(cb.param);
            if (le->response == 1 && !impl_->is_host) {
                {
                    std::lock_guard<std::mutex> lock(impl_->mu);
                    impl_->lobby_id = le->lobby;
                }
                uint64_t owner = impl_->s.GetLobbyOwner(impl_->mm, le->lobby);
                if (owner != 0 && owner != impl_->me) {
                    bool added = false;
                    uint32_t peer = impl_->get_or_add_peer(owner, added);
                    if (added) {
                        LinkEvent ev;
                        ev.type = LinkEvent::Type::Connect;
                        ev.peer = peer;
                        out.push_back(std::move(ev));
                    }
                }
            }
        } else if (cb.callback == kCbSessionRequest && cb.param) {
            uint64_t sender = impl_->s.IdentGet(cb.param);
            impl_->s.AcceptSession(impl_->msgs, cb.param);
            if (sender != 0 && sender != impl_->me) {
                bool added = false;
                uint32_t peer = impl_->get_or_add_peer(sender, added);
                if (added) {
                    LinkEvent ev;
                    ev.type = LinkEvent::Type::Connect;
                    ev.peer = peer;
                    out.push_back(std::move(ev));
                }
            }
        } else if (cb.callback == kCbSessionFailed && cb.param) {
            /* First field of SteamNetworkingMessagesSessionFailed_t is SteamNetConnectionInfo_t
             * whose first field is m_identityRemote (at offset 0). */
            uint64_t sender = impl_->s.IdentGet(cb.param);
            auto it = impl_->steam_to_peer.find(sender);
            if (it != impl_->steam_to_peer.end()) {
                LinkEvent ev;
                ev.type = LinkEvent::Type::Disconnect;
                ev.peer = it->second;
                out.push_back(std::move(ev));
                impl_->peer_to_steam.erase(it->second);
                impl_->steam_to_peer.erase(it);
            }
        } else if (cb.callback == kCbLobbyChatUpdate && cb.param &&
                   cb.param_size >= static_cast<int32_t>(sizeof(LobbyChatUpdate))) {
            auto* lcu = reinterpret_cast<const LobbyChatUpdate*>(cb.param);
            /* k_EChatMemberStateChangeLeft (0x02) | Disconnected (0x04) | Kicked (0x08) | Banned (0x10) */
            if (lcu->state & 0x1Eu) {
                auto it = impl_->steam_to_peer.find(lcu->user_changed);
                if (it != impl_->steam_to_peer.end()) {
                    LinkEvent ev;
                    ev.type = LinkEvent::Type::Disconnect;
                    ev.peer = it->second;
                    out.push_back(std::move(ev));
                    impl_->peer_to_steam.erase(it->second);
                    impl_->steam_to_peer.erase(it);
                }
            }
        }
        impl_->s.FreeLastCallback(impl_->pipe);
    }

    for (int ch = 0; ch < 2; ch++) {
        void* batch[64];
        int count = impl_->s.ReceiveMessages(impl_->msgs, ch, batch, 64);
        for (int i = 0; i < count; i++) {
            auto* msg = static_cast<MsgHead*>(batch[i]);
            uint64_t sender = impl_->s.IdentGet(static_cast<const uint8_t*>(batch[i]) + 16);
            if (sender != 0 && sender != impl_->me && msg->data && msg->size > 0) {
                bool added = false;
                uint32_t peer = impl_->get_or_add_peer(sender, added);
                if (added) {
                    LinkEvent conn;
                    conn.type = LinkEvent::Type::Connect;
                    conn.peer = peer;
                    out.push_back(std::move(conn));
                }
                LinkEvent ev;
                ev.type = LinkEvent::Type::Receive;
                ev.peer = peer;
                const auto* bytes = static_cast<const uint8_t*>(msg->data);
                ev.data.assign(bytes, bytes + msg->size);
                out.push_back(std::move(ev));
            }
            impl_->s.MessageRelease(batch[i]);
        }
    }

    if (out.empty() && timeout_ms > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(timeout_ms));
    }
}

void SteamLink::send(uint32_t peer, uint8_t channel, bool reliable,
                     const uint8_t* data, size_t len) {
    if (!impl_->initialized || !data || len == 0) {
        return;
    }
    int flags = reliable ? kSendReliable : kSendUnreliableNoDelay;

    auto send_one = [&](uint64_t steam_id) {
        uint8_t ident[kIdentSize] = {};
        impl_->s.IdentSet(ident, steam_id);
        impl_->s.SendMessageToUser(impl_->msgs, ident, data, static_cast<uint32_t>(len),
                                   flags, static_cast<int>(channel));
    };

    if (peer == kLinkBroadcast) {
        for (const auto& kv : impl_->peer_to_steam) {
            send_one(kv.second);
        }
    } else {
        auto it = impl_->peer_to_steam.find(peer);
        if (it != impl_->peer_to_steam.end()) {
            send_one(it->second);
        }
    }
}

void SteamLink::flush() {}

void SteamLink::disconnect(uint32_t peer) {
    auto it = impl_->peer_to_steam.find(peer);
    if (it == impl_->peer_to_steam.end()) {
        return;
    }
    if (impl_->initialized) {
        uint8_t ident[kIdentSize] = {};
        impl_->s.IdentSet(ident, it->second);
        impl_->s.CloseSession(impl_->msgs, ident);
    }
    impl_->steam_to_peer.erase(it->second);
    impl_->peer_to_steam.erase(it);
}

uint32_t SteamLink::ping_ms() const {
    return 0;
}

void SteamLink::close() {
    if (!impl_->initialized) {
        return;
    }
    for (const auto& kv : impl_->peer_to_steam) {
        uint8_t ident[kIdentSize] = {};
        impl_->s.IdentSet(ident, kv.second);
        impl_->s.CloseSession(impl_->msgs, ident);
    }
    impl_->peer_to_steam.clear();
    impl_->steam_to_peer.clear();

    uint64_t lid = 0;
    {
        std::lock_guard<std::mutex> lock(impl_->mu);
        lid = impl_->lobby_id;
        impl_->lobby_id = 0;
    }
    if (lid != 0) {
        impl_->s.LeaveLobby(impl_->mm, lid);
    }
    impl_->s.SetRichPresence(impl_->friends, "connect", nullptr);
    impl_->s.Shutdown();
    impl_->initialized = false;
#ifdef _WIN32
    if (impl_->s.lib) {
        FreeLibrary(impl_->s.lib);
        impl_->s.lib = nullptr;
    }
#else
    if (impl_->s.lib) {
        dlclose(impl_->s.lib);
        impl_->s.lib = nullptr;
    }
#endif
}

std::string SteamLink::lobby_id() const {
    std::lock_guard<std::mutex> lock(impl_->mu);
    if (impl_->lobby_id == 0) {
        return {};
    }
    return std::to_string(impl_->lobby_id);
}

} // namespace bcnet

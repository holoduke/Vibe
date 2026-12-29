#pragma once
// macOS only: what src/engine/net/net.cpp uses of Winsock and the IP helper, over BSD sockets.
#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

using SOCKET = int;
using ULONG = unsigned long;
using BOOL = int;
constexpr BOOL TRUE = 1, FALSE = 0;
inline uint64_t GetTickCount64() {
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
constexpr SOCKET INVALID_SOCKET = -1;
inline int closesocket(SOCKET s) { return ::close(s); }
inline int ioctlsocket(SOCKET s, unsigned long what, u_long* on) {
    int v = int(*on);
    return ::ioctl(s, what, &v);
}
inline int WSAGetLastError() { return errno; }
// (Winsock's address length is an int)
inline int recvfrom(SOCKET s, char* to, size_t n, int flags, sockaddr* from, int* len) {
    socklen_t l = socklen_t(*len);
    const ssize_t got = ::recvfrom(s, static_cast<void*>(to), n, flags, from, &l);
    *len = int(l);
    return int(got);
}

constexpr ULONG GAA_FLAG_SKIP_ANYCAST = 2, GAA_FLAG_SKIP_MULTICAST = 4, GAA_FLAG_SKIP_DNS_SERVER = 8;
constexpr ULONG NO_ERROR = 0, ERROR_BUFFER_OVERFLOW = 111, ERROR_NO_DATA = 232;
constexpr int IfOperStatusUp = 1, IfOperStatusDown = 2;
constexpr ULONG IF_TYPE_OTHER = 1, IF_TYPE_SOFTWARE_LOOPBACK = 24;
struct SOCKET_ADDRESS { sockaddr* lpSockaddr; int iSockaddrLength; };
struct IP_ADAPTER_UNICAST_ADDRESS { IP_ADAPTER_UNICAST_ADDRESS* Next; SOCKET_ADDRESS Address; uint8_t OnLinkPrefixLength; };
struct IP_ADAPTER_ADDRESSES {
    IP_ADAPTER_ADDRESSES* Next;
    int OperStatus;
    ULONG IfType;
    IP_ADAPTER_UNICAST_ADDRESS* FirstUnicastAddress;
};

// One entry per IPv4 address. As on Windows: too small a buffer returns ERROR_BUFFER_OVERFLOW and the size needed.
inline ULONG GetAdaptersAddresses(int family, ULONG, void*, IP_ADAPTER_ADDRESSES* out, ULONG* size) {
    struct Entry { IP_ADAPTER_ADDRESSES a; IP_ADAPTER_UNICAST_ADDRESS u; sockaddr_in sa; };
    ifaddrs* all = nullptr;
    if (::getifaddrs(&all) != 0) return ULONG(errno);
    const auto wanted = [&](const ifaddrs* i) { return i->ifa_addr && i->ifa_netmask && i->ifa_addr->sa_family == family; };
    ULONG n = 0;
    for (const ifaddrs* i = all; i; i = i->ifa_next) n += wanted(i) ? 1 : 0;
    const ULONG need = n * ULONG(sizeof(Entry));
    ULONG result = n ? NO_ERROR : ERROR_NO_DATA;
    if (need > *size) {
        *size = need;
        result = ERROR_BUFFER_OVERFLOW;
    } else if (n) {
        auto* e = reinterpret_cast<Entry*>(out);
        ULONG k = 0;
        for (const ifaddrs* i = all; i; i = i->ifa_next) {
            if (!wanted(i)) continue;
            Entry& x = e[k++];
            std::memcpy(&x.sa, i->ifa_addr, sizeof(x.sa));
            const uint32_t mask = reinterpret_cast<const sockaddr_in*>(i->ifa_netmask)->sin_addr.s_addr;
            x.u = { nullptr, { reinterpret_cast<sockaddr*>(&x.sa), int(sizeof(x.sa)) }, uint8_t(__builtin_popcount(mask)) };
            x.a = { k < n ? &e[k].a : nullptr, (i->ifa_flags & IFF_UP) ? IfOperStatusUp : IfOperStatusDown,
                    (i->ifa_flags & IFF_LOOPBACK) ? IF_TYPE_SOFTWARE_LOOPBACK : IF_TYPE_OTHER, &x.u };
        }
    }
    ::freeifaddrs(all);
    return result;
}

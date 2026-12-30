// SPDX-License-Identifier: GPL-2.0-or-later
// A restricted guest reaches one separate, ephemeral loopback server.
#include "host_net.h"
#include "host_settings.h"
#include <cassert>

static void Ready(HostNet::PosixSockets &sockets, int id, unsigned bit)
{
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (!(sockets.Poll(id) & bit))
    {
        assert(std::chrono::steady_clock::now() < until);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

static void SettingsRoundTrip()
{
    char folder[] = "gateway-settings-XXXXXX";
    assert(mkdtemp(folder));
    HostSettings::FileOverride() = std::string(folder) + "/settings.ini";
    HostSettings::Settings settings;
    assert(HostSettings::Save(settings));
    assert(HostSettings::Load(settings) && settings.gateway_port == 0);
    settings.gateway_port = 65535;
    assert(HostSettings::Save(settings));
    assert(HostSettings::Load(settings) && settings.gateway_port == 65535);
    // An identical duplicate is invalid too, even after a settings save.
    FILE *file = fopen(HostSettings::File().c_str(), "a");
    assert(file);
    fputs("net.gateway_port = 65535\n", file);
    assert(fclose(file) == 0);
    assert(HostSettings::Load(settings) && settings.gateway_port < 0);
    assert(remove(HostSettings::File().c_str()) == 0);
    assert(rmdir(folder) == 0);
    HostSettings::FileOverride().clear();
}

int main()
{
    SettingsRoundTrip();
    assert(HostSettings::GatewayPort("1") == 1);
    assert(HostSettings::GatewayPort("65535") == 65535);
    for (const char *bad : {"", "0", "+1", "-1", "65536", "123x", "1234567890"})
        assert(HostSettings::GatewayPort(bad) < 0);

    constexpr unsigned loopback = 0x7f000001;
    HostNet::PosixSockets server;
    const int listener = server.Open(true);
    assert(listener >= 0 && server.Bind(listener, loopback, 0) == 0);
    unsigned address = 0, port = 0;
    assert(server.Name(listener, false, address, port) == 0 && address == loopback && port);
    assert(server.Listen(listener, 1) == 0);

    HostNet::PosixSockets guest(port);
    guest.SetOnline(true);
    assert(!guest.Online());
    assert(guest.ConfigureListen("any") && !guest.SetListen("any"));
    assert(guest.ListenAddress(0) == loopback && guest.ListenPolicy() == "127.0.0.1");
    NetHost::Interface interfaces[2];
    char name[32]{};
    assert(!guest.Interfaces(interfaces, 2) && !guest.HostName(name, sizeof name));
    assert(guest.Query("example.invalid", 0) < 0 && guest.Query(nullptr, loopback) < 0);
    assert(guest.OpenIcmp() == -NetHost::Access);
    const int udp = guest.Open(false);
    assert(udp >= 0 && guest.Bind(udp, 0, 0) == 0);
    assert(guest.Connect(udp, loopback, port) == -NetHost::Access);
    assert(guest.Send(udp, "x", 1, 0) == -NetHost::Access);
    assert(guest.SendTo(udp, "x", 1, 0, loopback, port) == -NetHost::Access);
    assert(guest.Membership(udp, true, 0xe0000001, 0) == -NetHost::Access);
    assert(guest.Receive(udp, name, 1, 0, nullptr, nullptr) == -NetHost::Access);
    guest.Close(udp);

    const int client = guest.Open(true);
    assert(client >= 0);
    unsigned local = 0, ephemeral = 0;
    assert(guest.Bind(client, loopback, port) == -NetHost::Access);
    assert(guest.Bind(client, 0, 0) == 0);
    assert(guest.Name(client, false, local, ephemeral) == 0 && local == loopback && ephemeral);
    assert(guest.Listen(client, 1) == -NetHost::Access);
    assert(guest.Accept(client, local, ephemeral) == -NetHost::Access);
    assert(guest.Connect(client, loopback, port == 65535 ? 1 : port + 1) == -NetHost::Access);
    assert(guest.Connect(client, 0x7f000002, port) == -NetHost::Access);
    assert(guest.Connect(client, 0, port) == -NetHost::Access);
    const int result = guest.Connect(client, loopback, port);
    assert(result == 0 || result == -NetHost::InProgress);
    Ready(server, listener, NetHost::Readable);
    const int peer = server.Accept(listener, local, ephemeral);
    assert(peer >= 0 && local == loopback);
    Ready(guest, client, NetHost::Writable);
    assert(guest.Send(client, "x", 1, 0) == 1);
    Ready(server, peer, NetHost::Readable);
    char byte = 0;
    assert(server.Receive(peer, &byte, 1, 0, nullptr, nullptr) == 1 && byte == 'x');
    assert(server.Send(peer, "y", 1, 0) == 1);
    Ready(guest, client, NetHost::Readable);
    assert(guest.Receive(client, &byte, 1, 0, nullptr, nullptr) == 1 && byte == 'y');
    server.Close(peer);
    server.Close(listener);
    Ready(guest, client, NetHost::Readable | NetHost::HungUp);
    assert(guest.Receive(client, &byte, 1, 0, nullptr, nullptr) == 0);
    guest.Close(client);

    // Losing the service must not authorize the next socket or retain a
    // previous connection when the provider reuses a descriptor slot.
    const int next = guest.Open(true);
    assert(next >= 0 && !guest.Online());
    assert(guest.Send(next, "x", 1, 0) == -NetHost::Access);
    assert(guest.Connect(next, loopback, port == 65535 ? 1 : port + 1) == -NetHost::Access);
    guest.Close(next);
    puts("HOST GATEWAY PASS");
}

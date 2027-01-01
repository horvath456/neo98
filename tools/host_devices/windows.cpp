// SPDX-License-Identifier: GPL-2.0-or-later
// Windows devices for the guest: removable drives, optical discs, USB,
// the camera and the wireless adapter of this PC.
#include "platform.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <wlanapi.h>
#include <winioctl.h>
#include <setupapi.h>
#include <iphlpapi.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace HostDeviceService
{
namespace
{
std::string Utf8(const wchar_t *text)
{
    if (!text || !*text)
        return {};
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (bytes <= 1)
        return {};
    std::string out(size_t(bytes - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), bytes, nullptr, nullptr);
    return out;
}

std::wstring Wide(const char *text)
{
    if (!text || !*text)
        return {};
    const int units = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (units <= 1)
        return {};
    std::wstring out(size_t(units - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, out.data(), units);
    return out;
}

std::string Xml(const std::string &text)
{
    std::string out;
    for (unsigned char c : text)
    {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out += char(c);
    }
    return out;
}

class Windows final : public Platform
{
    std::map<unsigned, Medium> media;
    HANDLE wlan = nullptr;
    GUID adapter_guid{};
    bool have_adapter = false;
    unsigned adapter = 0;
    std::map<unsigned, WLAN_AVAILABLE_NETWORK> networks;
    IMFMediaSource *camera_source = nullptr;
    IMFSourceReader *camera_reader = nullptr;
    unsigned camera_id = 0, camera_sequence = 0;
    std::map<unsigned, IMFActivate *> cameras;
    bool mf_ready = false;

    void CloseCamera()
    {
        if (camera_reader) { camera_reader->Release(); camera_reader = nullptr; }
        if (camera_source) { camera_source->Shutdown(); camera_source->Release(); camera_source = nullptr; }
        camera_id = 0;
    }
    void DropCameras()
    {
        for (auto &item : cameras)
            if (item.second) item.second->Release();
        cameras.clear();
    }
    void CloseCameras()
    {
        CloseCamera();
        DropCameras();
    }
    bool OpenWlan()
    {
        if (wlan)
            return true;
        DWORD version = 0;
        return WlanOpenHandle(2, nullptr, &version, &wlan) == ERROR_SUCCESS;
    }
    bool SelectAdapter()
    {
        have_adapter = false;
        if (!OpenWlan())
            return false;
        PWLAN_INTERFACE_INFO_LIST list = nullptr;
        if (WlanEnumInterfaces(wlan, nullptr, &list) != ERROR_SUCCESS || !list)
            return false;
        const unsigned want = adapter < list->dwNumberOfItems ? adapter : 0;
        if (want < list->dwNumberOfItems)
        {
            adapter_guid = list->InterfaceInfo[want].InterfaceGuid;
            have_adapter = true;
        }
        WlanFreeMemory(list);
        return have_adapter;
    }
    void Wifi(AH_Status &out)
    {
        if (!OpenWlan())
        {
            Text(out.message, "Windows could not open the wireless service.");
            return;
        }
        PWLAN_INTERFACE_INFO_LIST list = nullptr;
        if (WlanEnumInterfaces(wlan, nullptr, &list) != ERROR_SUCCESS || !list)
            return;
        out.features |= AH_WIFI;
        out.adapters = 0;
        for (DWORD i = 0; i < list->dwNumberOfItems && out.adapters < AH_MAX_ADAPTERS; ++i)
        {
            Text(out.adapter_name[out.adapters], Utf8(list->InterfaceInfo[i].strInterfaceDescription));
            ++out.adapters;
        }
        if (adapter >= out.adapters)
            adapter = 0;
        out.adapter = adapter;
        if (!list->dwNumberOfItems)
        {
            WlanFreeMemory(list);
            return;
        }
        const WLAN_INTERFACE_INFO &info = list->InterfaceInfo[adapter < list->dwNumberOfItems ? adapter : 0];
        adapter_guid = info.InterfaceGuid;
        have_adapter = true;
        out.wifi_on = info.isState != wlan_interface_state_not_ready;
        WLAN_RADIO_STATE *radio = nullptr;
        DWORD radio_bytes = 0;
        if (WlanQueryInterface(wlan, &info.InterfaceGuid, wlan_intf_opcode_radio_state, nullptr, &radio_bytes,
                               reinterpret_cast<PVOID *>(&radio), nullptr) == ERROR_SUCCESS && radio)
        {
            bool on = false;
            for (DWORD i = 0; i < radio->dwNumberOfPhys; ++i)
                on = on || radio->PhyRadioState[i].dot11SoftwareRadioState == dot11_radio_state_on;
            out.wifi_on = on;
            WlanFreeMemory(radio);
        }
        out.wifi_connected = info.isState == wlan_interface_state_connected;
        WLAN_CONNECTION_ATTRIBUTES *connected = nullptr;
        DWORD connected_bytes = 0;
        if (out.wifi_connected &&
            WlanQueryInterface(wlan, &info.InterfaceGuid, wlan_intf_opcode_current_connection, nullptr, &connected_bytes,
                               reinterpret_cast<PVOID *>(&connected), nullptr) == ERROR_SUCCESS && connected)
        {
            const auto &assoc = connected->wlanAssociationAttributes;
            out.wifi_bitrate = assoc.ulRxRate;
            std::string name(reinterpret_cast<const char *>(assoc.dot11Ssid.ucSSID), assoc.dot11Ssid.uSSIDLength);
            Text(out.wifi_name, name);
            WlanFreeMemory(connected);
        }
        if (out.wifi_connected)
        {
            ULONG bytes = 0;
            GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                 nullptr, nullptr, &bytes);
            std::vector<unsigned char> buffer(bytes);
            auto *addresses = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
            if (bytes && GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                              nullptr, addresses, &bytes) == NO_ERROR)
            {
                wchar_t guid[64] = {};
                StringFromGUID2(info.InterfaceGuid, guid, 64);
                const std::string wanted = Utf8(guid);
                for (auto *adapter_info = addresses; adapter_info; adapter_info = adapter_info->Next)
                {
                    if (adapter_info->AdapterName && !_stricmp(adapter_info->AdapterName, wanted.c_str()))
                    {
                        for (auto *unicast = adapter_info->FirstUnicastAddress; unicast; unicast = unicast->Next)
                        {
                            auto *in = reinterpret_cast<sockaddr_in *>(unicast->Address.lpSockaddr);
                            if (in && in->sin_family == AF_INET)
                            {
                                out.wifi_address = in->sin_addr.S_un.S_addr;
                                break;
                            }
                        }
                    }
                }
            }
        }
        networks.clear();
        PWLAN_AVAILABLE_NETWORK_LIST available = nullptr;
        if (WlanGetAvailableNetworkList(wlan, &info.InterfaceGuid, 0, nullptr, &available) == ERROR_SUCCESS && available)
        {
            for (DWORD i = 0; i < available->dwNumberOfItems; ++i)
            {
                const WLAN_AVAILABLE_NETWORK &net = available->Network[i];
                if (!net.dot11Ssid.uSSIDLength)
                    continue;
                std::string ssid(reinterpret_cast<const char *>(net.dot11Ssid.ucSSID), net.dot11Ssid.uSSIDLength);
                const unsigned id = Id("wifi:" + ssid);
                AH_Network item{};
                item.id = id;
                item.ssid_bytes = unsigned(ssid.size() < 32 ? ssid.size() : 32);
                memcpy(item.ssid, ssid.data(), item.ssid_bytes);
                Text(item.name, ssid);
                item.signal = net.wlanSignalQuality;
                if (net.bSecurityEnabled) item.flags |= AH_NET_SECURE;
                if (net.dot11DefaultAuthAlgorithm == DOT11_AUTH_ALGO_WPA3_SAE)
                    item.flags |= AH_NET_SAE;
                if (net.dot11DefaultAuthAlgorithm == DOT11_AUTH_ALGO_RSNA ||
                    net.dot11DefaultAuthAlgorithm == DOT11_AUTH_ALGO_WPA ||
                    net.dot11DefaultAuthAlgorithm == DOT11_AUTH_ALGO_WPA3)
                    item.flags |= AH_NET_ENTERPRISE;
                if (net.dot11DefaultCipherAlgorithm == DOT11_CIPHER_ALGO_WEP ||
                    net.dot11DefaultCipherAlgorithm == DOT11_CIPHER_ALGO_WEP40 ||
                    net.dot11DefaultCipherAlgorithm == DOT11_CIPHER_ALGO_WEP104)
                    item.flags |= AH_NET_WEP;
                if (net.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) item.flags |= AH_NET_ACTIVE;
                if (net.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE) item.flags |= AH_NET_SAVED;
                networks[id] = net;
                auto found = false;
                for (unsigned n = 0; n < out.networks; ++n)
                    if (out.network[n].id == id) { out.network[n] = item; found = true; break; }
                if (!found && out.networks < AH_MAX_NETWORKS)
                    out.network[out.networks++] = item;
            }
            WlanFreeMemory(available);
        }
        WlanFreeMemory(list);
    }
    void Usb(AH_Status &out)
    {
        out.features |= AH_USB;
        HDEVINFO devices = SetupDiGetClassDevsA(nullptr, "USB", nullptr, DIGCF_PRESENT | DIGCF_ALLCLASSES);
        if (devices == INVALID_HANDLE_VALUE)
            return;
        SP_DEVINFO_DATA info{};
        info.cbSize = sizeof info;
        for (DWORD index = 0; SetupDiEnumDeviceInfo(devices, index, &info) && out.devices < AH_MAX_DEVICES; ++index)
        {
            char hardware[256] = {};
            if (!SetupDiGetDeviceRegistryPropertyA(devices, &info, SPDRP_HARDWAREID, nullptr,
                                                   reinterpret_cast<PBYTE>(hardware), sizeof hardware, nullptr))
                continue;
            const char *vid = strstr(hardware, "VID_");
            const char *pid = strstr(hardware, "PID_");
            if (!vid || !pid)
                continue;
            char name[192] = {};
            if (!SetupDiGetDeviceRegistryPropertyA(devices, &info, SPDRP_FRIENDLYNAME, nullptr,
                                                   reinterpret_cast<PBYTE>(name), sizeof name, nullptr))
                SetupDiGetDeviceRegistryPropertyA(devices, &info, SPDRP_DEVICEDESC, nullptr,
                                                  reinterpret_cast<PBYTE>(name), sizeof name, nullptr);
            auto &device = out.device[out.devices++];
            device = {};
            device.id = Id(hardware);
            device.vendor = strtoul(vid + 4, nullptr, 16);
            device.product = strtoul(pid + 4, nullptr, 16);
            Text(device.name, name[0] ? name : hardware);
            Text(device.kind, "USB device");
        }
        SetupDiDestroyDeviceInfoList(devices);
    }
    void Cameras(AH_Status &out)
    {
        DropCameras();
        if (!mf_ready)
        {
            if (FAILED(MFStartup(MF_VERSION)))
                return;
            mf_ready = true;
        }
        IMFAttributes *attributes = nullptr;
        if (FAILED(MFCreateAttributes(&attributes, 1)))
            return;
        attributes->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
        IMFActivate **found = nullptr;
        UINT32 count = 0;
        if (SUCCEEDED(MFEnumDeviceSources(attributes, &found, &count)))
        {
            for (UINT32 i = 0; i < count; ++i)
            {
                WCHAR *name = nullptr;
                UINT32 length = 0;
                found[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &name, &length);
                const std::string label = name ? Utf8(name) : "Camera";
                CoTaskMemFree(name);
                const unsigned id = Id("camera:" + label + std::to_string(i));
                cameras[id] = found[i];
                out.features |= AH_CAMERA;
                if (!out.camera_id)
                    out.camera_id = id;
                if (out.devices < AH_MAX_DEVICES)
                {
                    auto &device = out.device[out.devices++];
                    device = {};
                    device.id = id;
                    Text(device.name, label);
                    Text(device.kind, "Camera");
                }
            }
            CoTaskMemFree(found);
        }
        attributes->Release();
        if (camera_id && !cameras.count(camera_id))
            CloseCamera();
    }
    unsigned StartCamera(unsigned id)
    {
        CloseCamera();
        auto found = cameras.find(id);
        if (found == cameras.end() || !found->second)
            return 1167;
        if (FAILED(found->second->ActivateObject(IID_PPV_ARGS(&camera_source))))
        {
            camera_source = nullptr;
            return 5;
        }
        if (FAILED(MFCreateSourceReaderFromMediaSource(camera_source, nullptr, &camera_reader)))
        {
            CloseCamera();
            return 21;
        }
        IMFMediaType *type = nullptr;
        if (FAILED(MFCreateMediaType(&type)))
        {
            CloseCamera();
            return 8;
        }
        type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        const HRESULT chosen = camera_reader->SetCurrentMediaType(
            DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, type);
        type->Release();
        if (FAILED(chosen))
        {
            CloseCamera();
            return 50;
        }
        camera_id = id;
        return 0;
    }

  public:
    Windows()
    {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    }
    ~Windows() override
    {
        CloseCameras();
        if (mf_ready)
            MFShutdown();
        if (wlan)
            WlanCloseHandle(wlan, nullptr);
    }
    void Refresh(AH_Status &out, std::map<unsigned, Medium> &result) override
    {
        result.clear();
        out.media = 0;
        const DWORD mask = GetLogicalDrives();
        for (unsigned i = 0; i < 26; ++i)
        {
            if (!(mask & (1u << i)))
                continue;
            char root[] = {char('A' + i), ':', '\\', 0};
            const UINT type = GetDriveTypeA(root);
            if (type != DRIVE_REMOVABLE && type != DRIVE_CDROM)
                continue;
            char name[64];
            snprintf(name, sizeof name, "%s %c:", type == DRIVE_CDROM ? "CD-ROM" : "Removable disk", char('A' + i));
            Medium medium;
            medium.id = Id(root);
            medium.flags = type == DRIVE_CDROM ? AH_MEDIA_OPTICAL | AH_MEDIA_READONLY : 0;
            if (i < 2)
                medium.flags |= AH_MEDIA_FLOPPY;
            char volume[MAX_PATH] = {};
            if (GetVolumeInformationA(root, volume, sizeof volume, nullptr, nullptr, nullptr, nullptr, 0))
                medium.flags |= AH_MEDIA_MOUNTED;
            medium.name = name;
            medium.path = root;
            result[medium.id] = medium;
            if (out.media < AH_MAX_MEDIA)
            {
                auto &slot = out.medium[out.media++];
                slot = {};
                slot.id = medium.id;
                slot.flags = medium.flags;
                Text(slot.name, medium.name);
            }
        }
        out.features |= AH_MEDIA;
        media = result;
        DropClaimed(out, media);
        result = media;
        if (wifi)
            Wifi(out);
        Usb(out);
        Cameras(out);
    }
    unsigned Action(const AH_Request &request, std::string &message) override
    {
        if (request.action == AH_CAMERA_STOP)
        {
            CloseCamera();
            return 0;
        }
        if (request.action == AH_CAMERA_START)
        {
            const unsigned error = StartCamera(request.id);
            if (error == 5)
                message = "Windows does not let Neo98 open the camera. Allow camera access for desktop apps, then open Camera again.";
            return error;
        }
        if (request.action == AH_SELECT_ADAPTER)
        {
            adapter = request.id < AH_MAX_ADAPTERS ? request.id : 0;
            return 0;
        }
        if (!SelectAdapter())
        {
            message = "This PC has no wireless adapter Neo98 can use.";
            return 1167;
        }
        if (request.action == AH_WIFI_ON || request.action == AH_WIFI_OFF)
        {
            WLAN_PHY_RADIO_STATE state{};
            state.dwPhyIndex = 0;
            state.dot11SoftwareRadioState = request.action == AH_WIFI_ON ? dot11_radio_state_on : dot11_radio_state_off;
            if (WlanSetInterface(wlan, &adapter_guid, wlan_intf_opcode_radio_state, sizeof state, &state, nullptr) == ERROR_SUCCESS)
                return 0;
            message = "Windows could not change the wireless radio.";
            return 5;
        }
        if (request.action == AH_SCAN)
            return WlanScan(wlan, &adapter_guid, nullptr, nullptr, nullptr) == ERROR_SUCCESS ? 0 : 5;
        if (request.action == AH_DISCONNECT)
            return WlanDisconnect(wlan, &adapter_guid, nullptr) == ERROR_SUCCESS ? 0 : 5;
        if (request.action == AH_FORGET)
        {
            auto found = networks.find(request.id);
            if (found == networks.end())
                return 1168;
            const wchar_t *name = found->second.strProfileName[0] ? found->second.strProfileName : nullptr;
            std::wstring fallback;
            if (!name)
            {
                const std::string ssid(reinterpret_cast<const char *>(found->second.dot11Ssid.ucSSID),
                                       found->second.dot11Ssid.uSSIDLength);
                fallback = Wide(ssid.c_str());
                name = fallback.c_str();
            }
            return WlanDeleteProfile(wlan, &adapter_guid, name, nullptr) == ERROR_SUCCESS ? 0 : 5;
        }
        if (request.action == AH_CONNECT || request.action == AH_CONNECT_HIDDEN)
        {
            std::string ssid;
            unsigned flags = request.flags;
            if (request.action == AH_CONNECT_HIDDEN)
            {
                ssid.assign(request.ssid, strnlen(request.ssid, 32));
                if (ssid.empty())
                    return 87;
            }
            else
            {
                auto found = networks.find(request.id);
                if (found == networks.end())
                    return 1167;
                if (found->second.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED)
                    return 0;
                ssid.assign(reinterpret_cast<const char *>(found->second.dot11Ssid.ucSSID), found->second.dot11Ssid.uSSIDLength);
                if ((found->second.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE) && !request.password[0])
                {
                    WLAN_CONNECTION_PARAMETERS parameters{};
                    parameters.wlanConnectionMode = wlan_connection_mode_profile;
                    parameters.strProfile = found->second.strProfileName;
                    parameters.dot11BssType = found->second.dot11BssType;
                    return WlanConnect(wlan, &adapter_guid, &parameters, nullptr) == ERROR_SUCCESS ? 0 : 5;
                }
                if (found->second.bSecurityEnabled)
                    flags |= AH_HIDDEN_SECURE;
            }
            const bool secure = (flags & AH_HIDDEN_SECURE) || request.password[0];
            if (secure && !request.password[0])
                return 87;
            std::string profile =
                "<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">"
                "<name>" + Xml(ssid) + "</name><SSIDConfig><SSID><name>" + Xml(ssid) + "</name></SSID></SSIDConfig>"
                "<connectionType>ESS</connectionType><connectionMode>auto</connectionMode><MSM><security>";
            if (secure)
                profile += "<authEncryption><authentication>WPA2PSK</authentication><encryption>AES</encryption>"
                           "<useOneX>false</useOneX></authEncryption><sharedKey><keyType>passPhrase</keyType>"
                           "<protected>false</protected><keyMaterial>" + Xml(request.password) + "</keyMaterial></sharedKey>";
            else
                profile += "<authEncryption><authentication>open</authentication><encryption>none</encryption>"
                           "<useOneX>false</useOneX></authEncryption>";
            profile += "</security></MSM></WLANProfile>";
            const std::wstring wide_profile = Wide(profile.c_str());
            DWORD reason = 0;
            if (WlanSetProfile(wlan, &adapter_guid, 0, wide_profile.c_str(), nullptr, TRUE, nullptr, &reason) != ERROR_SUCCESS)
            {
                message = "Windows rejected the wireless profile.";
                return 5;
            }
            const std::wstring wide_ssid = Wide(ssid.c_str());
            WLAN_CONNECTION_PARAMETERS parameters{};
            parameters.wlanConnectionMode = wlan_connection_mode_profile;
            parameters.strProfile = wide_ssid.c_str();
            parameters.dot11BssType = dot11_BSS_type_infrastructure;
            if (WlanConnect(wlan, &adapter_guid, &parameters, nullptr) != ERROR_SUCCESS)
            {
                message = "Windows could not join that network.";
                return 5;
            }
            if (!(flags & AH_HIDDEN_SAVE) && request.action == AH_CONNECT_HIDDEN)
                WlanDeleteProfile(wlan, &adapter_guid, wide_ssid.c_str(), nullptr);
            return 0;
        }
        message = "This Windows device request is not one Neo98 carries out.";
        return 50;
    }
    unsigned Mount(unsigned id, std::string &path, std::string &) override
    {
        auto found = media.find(id);
        if (found == media.end())
            return 1167;
        path = found->second.path;
        return 0;
    }
    unsigned Eject(unsigned id, std::string &message) override
    {
        auto found = media.find(id);
        if (found == media.end())
            return 1167;
        char device[] = {'\\', '\\', '.', '\\', found->second.path[0], ':', 0};
        HANDLE volume = CreateFileA(device, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (volume == INVALID_HANDLE_VALUE)
        {
            message = "The drive could not be opened.";
            return 5;
        }
        DWORD ignored = 0;
        const BOOL ejected = DeviceIoControl(volume, IOCTL_STORAGE_EJECT_MEDIA, nullptr, 0, nullptr, 0, &ignored, nullptr);
        CloseHandle(volume);
        if (!ejected)
        {
            message = "The drive could not be ejected.";
            return 5;
        }
        return 0;
    }
    void CameraTick(AH_Frame &out) override
    {
        if (!camera_reader)
            return;
        DWORD stream = 0, flags = 0;
        LONGLONG timestamp = 0;
        IMFSample *sample = nullptr;
        if (FAILED(camera_reader->ReadSample(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, &stream, &flags, &timestamp, &sample)) || !sample)
            return;
        IMFMediaBuffer *buffer = nullptr;
        if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)) && buffer)
        {
            BYTE *bytes = nullptr;
            DWORD length = 0;
            if (SUCCEEDED(buffer->Lock(&bytes, nullptr, &length)) && bytes)
            {
                IMFMediaType *type = nullptr;
                UINT32 width = 0, height = 0;
                if (SUCCEEDED(camera_reader->GetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &type)) && type)
                {
                    MFGetAttributeSize(type, MF_MT_FRAME_SIZE, &width, &height);
                    type->Release();
                }
                if (width && height)
                    CopyFrame(out, bytes, width, height, width * 4);
                buffer->Unlock();
            }
            buffer->Release();
        }
        sample->Release();
    }
};
}

std::unique_ptr<Platform> MakePlatform() { return std::make_unique<Windows>(); }
void RequestPermission(unsigned) {}
}

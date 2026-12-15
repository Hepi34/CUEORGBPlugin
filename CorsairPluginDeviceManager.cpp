#include "CorsairPluginDeviceManager.h"
#include "NetworkClient.h"
#include "RGBController_Network.h"

#include <algorithm>
#include <future>
#include <fstream>
#include <unordered_set>

#include "PluginLog.h"

void ClientChanged(void* arg)
{
	CorsairPluginDeviceManager* pluginManager = static_cast<CorsairPluginDeviceManager*>(arg);
	pluginManager->DisconnectDevices();
	pluginManager->ConnectDevices();
}

CorsairPluginDeviceManager::CorsairPluginDeviceManager(void* pluginContext, _DeviceConnectionStatusChangeCallback callback,
	std::function<std::string(const std::string&)> imageHasher,
	std::function<std::string(const std::string&)> deviceHasher,
	std::function<std::wstring(const std::wstring&)> localPath)
	: mPluginContext(pluginContext)
	, mDeviceCallback(callback)
	, mNetworkClient(std::make_unique<NetworkClient>(mControllerList))
	, mImageHasher(imageHasher)
	, mDeviceHasher(deviceHasher)
	, mLocalFile(localPath)
	, mServicing(true)
{
	mNetworkClient->RegisterClientInfoChangeCallback(ClientChanged, this);
}

CorsairPluginDeviceManager::~CorsairPluginDeviceManager()
{
	Stop();

	if (mDeviceUpdateRequest.valid())
	{
		mDeviceUpdateRequest.wait();
	}
}

void CorsairPluginDeviceManager::Start()
{
	PluginLog::Open();
	PluginLog::Write("CUEORGBPlugin starting");

	if (ReadJson())
	{
		if (mSettings.contains("OpenRGB"))
		{
			const auto& openRGB = mSettings["OpenRGB"];
			if (openRGB.contains("Host"))
			{
				mNetworkClient->SetIP(openRGB["Host"].get<std::string>().c_str());
			}
			if (openRGB.contains("Port"))
			{
				mNetworkClient->SetPort(openRGB["Port"]);
			}
			if (openRGB.contains("Client"))
			{
				mNetworkClient->SetName(openRGB["Client"].get<std::string>().c_str());
			}
		}

		PluginLog::Write("Connecting to OpenRGB at %s:%d", mNetworkClient->GetIP(), (int)mNetworkClient->GetPort());
		mNetworkClient->StartClient();

		mServicing = true;
		mQueueServiceThread = std::make_unique<std::thread>(&CorsairPluginDeviceManager::ServiceThreadFunction, this);
	}
}

void CorsairPluginDeviceManager::Stop()
{
	mNetworkClient->StopClient();
	mServicing = false;
	if (mQueueServiceThread)
	{
		mQueueServiceThread->join();
	}
}

void CorsairPluginDeviceManager::ServiceThreadFunction()
{
	while (mServicing)
	{
		std::unordered_map<std::string, PendingLedColors> pending;
		{
			std::lock_guard<std::mutex> queueLock(mQueueLock);
			pending.swap(mPendingColors);
		}

		for (const auto& device : pending)
		{
			// An exception escaping this thread calls std::terminate and kills the whole plugin
			// host process (0xC0000409 in the iCUE logs), so never let one through.
			try
			{
				_SetColor(device.first, device.second);
			}
			catch (...)
			{
			}
		}

		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
}

bool CorsairPluginDeviceManager::SetColor(const char* deviceId, std::int32_t size, cue::dev::plugin::LedColor* ledsColors)
{
	if (!deviceId || size <= 0 || !ledsColors)
	{
		return true;
	}

	std::lock_guard<std::mutex> queueLock(mQueueLock);
	auto& pending = mPendingColors[deviceId];
	for (std::int32_t i = 0; i < size; ++i)
	{
		pending[ledsColors[i].ledId] = ledsColors[i];
	}
	return true;
}

bool CorsairPluginDeviceManager::_SetColor(const std::string& deviceId, const PendingLedColors& ledsColors)
{
	std::lock_guard<std::mutex> controllerLock(mNetworkClient->ControllerListMutex);
	std::lock_guard<std::mutex> deviceLock(mDeviceLock);

	auto it = mDeviceMap.find(deviceId);
	if (it == mDeviceMap.end())
	{
		return false;
	}

	auto controller = it->second->GetController();
	const auto& ledMapping = it->second->GetInfo().ledMapping;
	bool changed = false;

	// Color trace: what iCUE sent to which device (only logged when it differs from the last frame)
	const bool trace = mTraceLines < kMaxTraceLines;
	std::string incoming;
	std::string outgoing;
	if (trace)
	{
		for (const auto& entry : ledsColors)
		{
			char buf[64];
			snprintf(buf, sizeof(buf), " %d=(%d,%d,%d)", (int)entry.second.ledId, entry.second.r, entry.second.g, entry.second.b);
			incoming += buf;
		}
	}

	for (const auto& entry : ledsColors)
	{
		const auto& ledColor = entry.second;
		auto ledIt = ledMapping.find(ledColor.ledId);
		if (ledIt == ledMapping.end())
		{
			if (trace)
			{
				char buf[48];
				snprintf(buf, sizeof(buf), " id %d:unmapped", (int)ledColor.ledId);
				outgoing += buf;
			}
			continue;
		}

		// The mapping already holds the absolute OpenRGB color indices (resolved when the device was
		// read): one for a normal LED, all of them for "Entire Device".
		const auto& ledIndices = ledIt->second.second;
		const RGBColor color = ToRGBColor(ledColor.r, ledColor.g, ledColor.b);
		for (auto ledIndex : ledIndices)
		{
			if (ledIndex < controller->colors.size() && controller->colors[ledIndex] != color)
			{
				controller->colors[ledIndex] = color;
				changed = true;
			}
		}

		if (trace && !ledIndices.empty())
		{
			char buf[64];
			if (ledIndices.size() == 1)
			{
				snprintf(buf, sizeof(buf), " id %d->LED %d", (int)ledColor.ledId, (int)ledIndices.front());
			}
			else
			{
				snprintf(buf, sizeof(buf), " id %d->LEDs %d-%d", (int)ledColor.ledId, (int)ledIndices.front(), (int)ledIndices.back());
			}
			outgoing += buf;
		}
	}

	if (trace)
	{
		auto& last = mLastTrace[deviceId];
		auto& lastTime = mLastTraceTime[deviceId];
		const auto now = std::chrono::steady_clock::now();
		if (last != incoming && now - lastTime >= std::chrono::milliseconds(250))
		{
			last = incoming;
			lastTime = now;
			mTraceLines += 2;
			PluginLog::Write("iCUE -> \"%s\":%s", controller->name.c_str(), incoming.c_str());
			PluginLog::Write("   plugin -> OpenRGB device %u:%s%s", ((RGBController_Network*)controller)->GetDeviceIndex(),
				outgoing.c_str(), changed ? "" : " (no change, nothing sent)");
			if (mTraceLines >= kMaxTraceLines)
			{
				PluginLog::Write("Color trace limit reached, no more color logging this session");
			}
		}
	}

	// Log once per device that iCUE is actually sending colors, and how many of them hit a real LED
	if (mLoggedColorDevices.insert(deviceId).second)
	{
		std::size_t matched = 0;
		for (const auto& entry : ledsColors)
		{
			matched += ledMapping.count(entry.second.ledId);
		}
		PluginLog::Write("First colors from iCUE for \"%s\": %d LED(s) received, %d mapped to OpenRGB LEDs",
			controller->name.c_str(), (int)ledsColors.size(), (int)matched);
	}

	// iCUE pushes frames continuously, even for a static color. Some hardware (e.g. Gigabyte GPUs)
	// visibly re-applies its mode on every write and flickers, so only send when something changed.
	if (changed)
	{
		controller->UpdateLEDs();
	}
	return true;
}

cue::dev::plugin::DeviceInfo* CorsairPluginDeviceManager::GetDeviceInfo(const char* deviceId)
{
	std::lock_guard<std::mutex> networkLock(mNetworkClient->ControllerListMutex);
	std::lock_guard<std::mutex> deviceLock(mDeviceLock);

	auto it = mDeviceMap.find(deviceId);
	if (it != mDeviceMap.end())
	{
		return it->second->CreateDeviceInfo();
	}

	return nullptr;
}

cue::dev::plugin::DeviceView* CorsairPluginDeviceManager::GetDeviceView(const char* deviceId, std::int32_t index)
{
	std::lock_guard<std::mutex> networkLock(mNetworkClient->ControllerListMutex);
	std::lock_guard<std::mutex> deviceLock(mDeviceLock);

	auto it = mDeviceMap.find(deviceId);
	if (it != mDeviceMap.end())
	{
		return it->second->CreateDeviceView(index);
	}

	return nullptr;
}

void CorsairPluginDeviceManager::UpdateDevices(std::unordered_set<std::string> deviceSet, bool notifyHost)
{
	std::lock_guard<std::mutex> deviceLock(mDeviceLock);
	for (auto& deviceId : deviceSet)
	{
		auto it = mDeviceMap.find(deviceId);
		if (it != mDeviceMap.end())
		{
			it->second->GetController()->SetCustomMode(); // Calls SendRequest_ControllerData and waits for response
			if (it->second->ReadFromJson(mSettings, mDevices, true) && notifyHost)
			{
				mDeviceCallback(mPluginContext, deviceId.c_str(), 1);
			}
		}
	}
}

bool CorsairPluginDeviceManager::ReadJson()
{
	std::ifstream devices(mLocalFile(L"devices.json").c_str());
	nlohmann::json jd;
	if (!devices.is_open())
	{
		PluginLog::Write("ERROR: devices.json not found next to the plugin DLL - plugin will not start");
		return false;
	}
	try
	{
		devices >> jd;
	}
	catch (const std::exception& e)
	{
		PluginLog::Write("ERROR: devices.json is not valid JSON - plugin will not start: %s", e.what());
		devices.close();
		return false;
	}

	devices.close();

	if (!jd.is_array())
	{
		PluginLog::Write("WARNING: devices.json should be a list [ {...}, {...} ] of device entries");
	}
	else
	{
		PluginLog::Write("devices.json loaded, %d entries", (int)jd.size());
	}

	std::ifstream settings(mLocalFile(L"settings.json").c_str());
	nlohmann::json js;
	if (!settings.is_open())
	{
		PluginLog::Write("ERROR: settings.json not found next to the plugin DLL - plugin will not start");
		return false;
	}
	try
	{
		settings >> js;
	}
	catch (const std::exception& e)
	{
		PluginLog::Write("ERROR: settings.json is not valid JSON - plugin will not start: %s", e.what());
		settings.close();
		return false;
	}
	settings.close();
	PluginLog::Write("settings.json loaded, FallbackToDefaults: %s",
		js.is_object() && js.value("FallbackToDefaults", true) ? "true" : "false");

	// LED ids iCUE overrides on its own: with the device registered as a keyboard, iCUE kept id 68
	// (CLK_RightAlt in the keyboard id table) white whatever effect was active (issue #15, RAM).
	// Generated ids jump over these. "SkipLedIds": [] in settings.json turns this off.
	mSkipLedIds = { 68 };
	if (js.is_object() && js.contains("SkipLedIds") && js["SkipLedIds"].is_array())
	{
		mSkipLedIds.clear();
		for (const auto& id : js["SkipLedIds"])
		{
			if (id.is_number_integer() && id.get<std::int64_t>() > 0)
			{
				mSkipLedIds.push_back(id.get<std::uint32_t>());
			}
		}
	}
	std::string skipped;
	for (auto id : mSkipLedIds)
	{
		skipped += (skipped.empty() ? "" : ",") + std::to_string(id);
	}
	PluginLog::Write("LED ids never used for OpenRGB LEDs (SkipLedIds): %s", skipped.empty() ? "none" : skipped.c_str());

	mSettings = js;
	mDevices = jd;
	return true;
}

void CorsairPluginDeviceManager::ConnectDevices()
{
	std::lock_guard<std::mutex> deviceLock(mDeviceLock);

	// Every device needs its own, non-overlapping range of LED ids, otherwise iCUE treats LEDs
	// of different devices as the same LED (devices controlling each other / only one working).
	// Each device starts at least 50 ids after the previous one (same ids as before for small
	// devices), but bigger devices push the next device further out instead of overlapping it.
	constexpr std::uint32_t kMinIdStep = 50;
	std::uint32_t nextOffset = kMinIdStep;
	double runningPositionOffsetX = 0;

	std::unordered_set<std::string> deviceUpdate;
	mLoggedColorDevices.clear();
	PluginLog::Write("OpenRGB device list received: %d device(s)", (int)mControllerList.size());

	for (auto controller : mControllerList)
	{
		PluginLog::Write("----------------------------------------------------------------");
		PluginLog::Write("Device \"%s\"", controller->name.c_str());
		PluginLog::Write("  Type: %s, Location: \"%s\", Active mode: %s", device_type_to_str(controller->type).c_str(), controller->location.c_str(),
			controller->active_mode >= 0 && (size_t)controller->active_mode < controller->modes.size() ? controller->modes[controller->active_mode].name.c_str() : "?");
		PluginLog::Write("  OpenRGB index: %u, LEDs: %d, Colors: %d (OpenRGB server reported %d)", ((RGBController_Network*)controller)->GetDeviceIndex(),
			(int)controller->leds.size(), (int)controller->colors.size(), (int)controller->server_color_count);
		if (controller->server_color_count > 0 && controller->server_color_count < controller->colors.size())
		{
			PluginLog::Write("  NOTE: OpenRGB has fewer colors than the zones add up to, only the first %d are sent (otherwise OpenRGB ignores every update)",
				(int)controller->server_color_count);
		}
		if (controller->leds.size() != controller->colors.size())
		{
			PluginLog::Write("  NOTE: OpenRGB's LED list doesn't match its zones, zone LEDs are looked up by name in the LED list");
		}
		for (std::size_t m = 0; m < controller->modes.size(); ++m)
		{
			const auto& mode = controller->modes[m];
			PluginLog::Write("  Mode %d: \"%s\"%s%s", (int)m, mode.name.c_str(),
				(mode.flags & MODE_FLAG_HAS_PER_LED_COLOR) ? " (per-LED colors)" : "",
				(int)m == controller->active_mode ? "  <- active" : "");
		}
		// The plugin never changes the mode itself. Hardware modes like "Static" apply each color
		// change with their own (often slow or jumpy) transition, so iCUE effects need "Direct".
		if (controller->active_mode >= 0 && (size_t)controller->active_mode < controller->modes.size()
			&& controller->modes[controller->active_mode].name != "Direct")
		{
			for (const auto& mode : controller->modes)
			{
				if (mode.name == "Direct")
				{
					PluginLog::Write("  NOTE: active mode is \"%s\", but this device has a \"Direct\" mode. Select \"Direct\" in OpenRGB for smooth iCUE effects",
						controller->modes[controller->active_mode].name.c_str());
					break;
				}
			}
		}
		for (std::size_t z = 0; z < controller->zones.size(); ++z)
		{
			const auto& zone = controller->zones[z];
			PluginLog::Write("  Zone %d: \"%s\", %u LED(s), first LED index %u%s", (int)z, zone.name.c_str(), zone.leds_count,
				zone.start_idx, zone.leds_min != zone.leds_max ? " (resizable)" : "");
		}
		for (std::size_t l = 0; l < controller->leds.size(); ++l)
		{
			PluginLog::Write("  LED %d: \"%s\" (value %u)", (int)l, controller->leds[l].name.c_str(), controller->leds[l].value);
		}

		std::unique_ptr<CorsairPluginDevice> device = std::make_unique<CorsairPluginDevice>(controller);
		device->SetImageHasher(mImageHasher);
		device->SetDeviceHasher(mDeviceHasher);
		device->SetSkipLedIds(mSkipLedIds);
		std::uint32_t offset = nextOffset;
		device->SetIdOffset(offset);
		runningPositionOffsetX += 50;
		device->SetPositionOffsetX(runningPositionOffsetX);

		bool ok = device->ReadFromJson(mSettings, mDevices);

		// Reserve room for zones that are about to be resized, since their ids grow afterwards.
		std::uint32_t reserved = device->GetMaxLedId();
		std::uint32_t growth = 0;
		for (auto& zone : device->GetResizeMap())
		{
			if (zone.first < controller->zones.size() && zone.second > controller->zones[zone.first].leds_count)
			{
				growth += zone.second - controller->zones[zone.first].leds_count;
			}
		}
		nextOffset = (std::max)(offset + kMinIdStep, reserved + growth);

		if (!ok)
		{
			PluginLog::Write("  => NOT added to iCUE (devices.json entry or defaults could not be read)");
		}
		else
		{
			PluginLog::Write("  => Added to iCUE with %d controllable LED(s), LED ids %u-%u",
				(int)device->GetInfo().ledMapping.size(), offset + 1, (std::max)(offset + 1, device->GetMaxLedId()));
		}

		if (ok)
		{
			// Device needs a resize, send the resize packet and re-request the controller data
			// We will delay sending the notification to the host until the new data has come back
			if (device->GetResizeMap().size())
			{
				for (auto& zone : device->GetResizeMap())
				{
					controller->ResizeZone(zone.first, zone.second);
					deviceUpdate.emplace(device->GetInfo().deviceId);
				}
			}
			else
			{
				mDeviceCallback(mPluginContext, device->GetInfo().deviceId.c_str(), 1);
			}

			mDeviceMap.emplace(device->GetInfo().deviceId, std::move(device));
		}
	}

	// If there's a device that's the wrong size, send a device update and wait for the response
	// We need this in another thread because we call ConnectDevices from within the Changed devices callback, which has a lock on ControllerListMutex
	if (deviceUpdate.size())
	{
		if (mDeviceUpdateRequest.valid())
		{
			mDeviceUpdateRequest.wait();
		}

		mDeviceUpdateRequest = std::async(std::launch::async, &CorsairPluginDeviceManager::UpdateDevices, this, deviceUpdate, true);
	}
}


void CorsairPluginDeviceManager::DisconnectDevices()
{
	std::lock_guard<std::mutex> deviceLock(mDeviceLock);

	for (auto& device : mDeviceMap)
	{
		mDeviceCallback(mPluginContext, device.first.c_str(), 0);
	}
	mDeviceMap.clear();
}


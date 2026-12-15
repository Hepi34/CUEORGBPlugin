#pragma once

#include <string>
#include <unordered_set>
#include <unordered_map>
#include <vector>
#include <cstdint>
#include <mutex>
#include <memory>
#include <future>
#include <map>
#include <thread>
#include <atomic>
#include <chrono>

#include "CUESDKDevice.h"
#include "CorsairPluginDevice.h"
#include "json/json.hpp"

class NetworkClient;
class RGBController;

class CorsairPluginDeviceManager
{
public:
	CorsairPluginDeviceManager(void* pluginContext, _DeviceConnectionStatusChangeCallback callback,
		std::function<std::string(const std::string&)> imageHasher,
		std::function<std::string(const std::string&)> deviceHasher,
		std::function<std::wstring(const std::wstring&)> localPath);
	virtual ~CorsairPluginDeviceManager();

	virtual void Start();
	virtual void Stop();
	virtual bool ReadJson();
	virtual void ConnectDevices();
	virtual void DisconnectDevices();

	// Pending colors per device, keyed by ledId. Newer frames overwrite older ones so the
	// queue can never grow unbounded and partial updates from iCUE are merged correctly.
	typedef std::map<std::int32_t, cue::dev::plugin::LedColor> PendingLedColors;

	// CUE Calls
	virtual bool SetColor(const char* deviceId, std::int32_t size, cue::dev::plugin::LedColor* ledsColors);
	virtual cue::dev::plugin::DeviceInfo* GetDeviceInfo(const char* deviceId);
	virtual cue::dev::plugin::DeviceView* GetDeviceView(const char* deviceId, std::int32_t index);

protected:
	bool _SetColor(const std::string& deviceId, const PendingLedColors& ledsColors);

	void ServiceThreadFunction();

	void* mPluginContext;
	_DeviceConnectionStatusChangeCallback mDeviceCallback;
	nlohmann::json mSettings;
	nlohmann::json mDevices;

private:
	void UpdateDevices(std::unordered_set<std::string> deviceSet, bool notifyHost);

	std::mutex mQueueLock;
	std::unordered_map<std::string, PendingLedColors> mPendingColors;
	std::unique_ptr<std::thread> mQueueServiceThread;
	std::atomic_bool mServicing;

	std::mutex mDeviceLock;
	std::unordered_map<std::string, std::unique_ptr<CorsairPluginDevice>> mDeviceMap;
	std::future<void> mDeviceUpdateRequest;
	std::unordered_set<std::string> mLoggedColorDevices; // guarded by mDeviceLock
	std::vector<std::uint32_t> mSkipLedIds;              // from settings.json "SkipLedIds"

	// Color trace for the diagnostic log, guarded by mDeviceLock
	static constexpr int kMaxTraceLines = 600;
	int mTraceLines = 0;
	std::unordered_map<std::string, std::string> mLastTrace;
	std::unordered_map<std::string, std::chrono::steady_clock::time_point> mLastTraceTime;
	std::unique_ptr<NetworkClient> mNetworkClient;
	std::vector<RGBController*> mControllerList;

	std::function<std::string(const std::string&)> mImageHasher;
	std::function<std::string(const std::string&)> mDeviceHasher;
	std::function<std::wstring(const std::wstring&)> mLocalFile;
};
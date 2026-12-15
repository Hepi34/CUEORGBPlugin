#pragma once

#include <stdint.h>
#include <map>
#include <string>
#include <tchar.h>
#include <unordered_map>
#include <vector>
#include <functional>
#include <algorithm>
#include <json/json.hpp>

class RGBController;

namespace cue
{
namespace dev
{
namespace plugin
{
struct DeviceInfo;
struct DeviceView;
}
}
}


struct LEDData
{
	double x;
	double y;
};

struct ZoneData
{
	std::map<std::uint32_t, LEDData> ledData;
};

struct DeviceInfo
{
	std::string deviceName;
	std::string deviceId;
	std::string thumbnail;
	std::string promo;
	// iCUE led id -> (zone key, absolute OpenRGB color indices). Normally one index per iCUE LED;
	// the "Entire Device" zone maps one iCUE LED onto every OpenRGB LED of the device.
	std::unordered_map<std::uint32_t, std::pair<std::uint32_t, std::vector<std::uint32_t>>> ledMapping;
	std::map<std::uint32_t, ZoneData> zones; // keyed by OpenRGB zone index, or kEntireDeviceZone
};

struct DeviceView
{
	std::string image;
	std::string mask;
	std::map<std::int32_t, std::string> drawPath;
};
typedef std::map<std::int32_t, DeviceView> DeviceViews;

class CorsairPluginDevice
{
public:
	CorsairPluginDevice(RGBController* controller) : mController(controller) { }

	cue::dev::plugin::DeviceInfo* CreateDeviceInfo();
	cue::dev::plugin::DeviceView* CreateDeviceView(std::int32_t index);
	static void DestroyDeviceInfo(cue::dev::plugin::DeviceInfo* deviceInfo);
	static void DestroyDeviceView(cue::dev::plugin::DeviceView* deviceInfo);

	const DeviceInfo& GetInfo() const { return mDeviceInfo; }
	const DeviceViews& GetViews() const { return mDeviceViews; }
	RGBController* GetController() const { return mController; }

	bool ReadFromJson(const nlohmann::json& settings, const nlohmann::json& devices, bool clear = false);
	void SetImageHasher(std::function<std::string(const std::string&)> functor) { mImageHasher = functor; };
	void SetDeviceHasher(std::function<std::string(const std::string&)> functor) { mDeviceHasher = functor; }

	typedef std::unordered_map<std::uint32_t, std::uint32_t> ResizeMap;
	ResizeMap& GetResizeMap() { return mZoneResize; }

	std::uint32_t mIdOffset = 0;
	void SetIdOffset(std::uint32_t offset) { mIdOffset = offset; }

	double mPositionOffsetX = 0;
	void SetPositionOffsetX(double offset) { mPositionOffsetX = offset; }

	// Highest LED id this device reports to iCUE (or the offset itself if it has none)
	std::uint32_t GetMaxLedId() const;

	// LED ids iCUE is known to override (it keeps them white no matter what effect is active).
	// Generated ids skip these; explicit "LEDs" ids from the json are left alone.
	void SetSkipLedIds(const std::vector<std::uint32_t>& ids) { mSkipLedIds = ids; std::sort(mSkipLedIds.begin(), mSkipLedIds.end()); }

	// Zone key for the whole-device mapping. "Entire Device" isn't an OpenRGB zone: OpenRGB's GUI
	// offers it in the zone list, but the SDK only reports the real zones.
	static constexpr std::uint32_t kEntireDeviceZone = 0xFFFF;

protected:

	void GetDeviceInfoFromJson(const nlohmann::json& settings, const nlohmann::json& devices);
	bool GetDeviceViewFromJson(const nlohmann::json& settings, const nlohmann::json& devices);

	bool HasInconsistentLedList() const;
	std::size_t GetSendableColorCount() const;
	std::vector<std::uint32_t> GetZoneColorIndices(std::int32_t zoneIndex) const;

	// Resolves a "Zone" value (index or name) to a zone key. Names match exactly, then
	// case-insensitively with surrounding whitespace ignored - never by substring.
	bool ResolveZone(const nlohmann::json& spec, std::uint32_t& zoneKey) const;
	std::string ListZoneNames() const;

	// iCUE id for a device-relative id (offset added, skipped ids jumped over)
	std::uint32_t MakeLedId(std::uint32_t relativeId) const;
	// Next id after all real LEDs of the device, for padding and whole-device LEDs
	std::uint32_t NextVirtualLedId();

	bool MapEntireDevice(const char* reason);
	void LogLedCoverage() const;

	void ApplyDefaultsFromJson(const nlohmann::json& settings);
	bool HasLeds() const;

	bool ReadZonesFromJson(const nlohmann::json& zone);
	void ReadViewFromJson(const nlohmann::json& view, DeviceView& deviceView);
	void GeneratePolys(std::uint32_t zoneKey, std::int32_t left, std::int32_t top, std::int32_t right, std::int32_t bottom,
		std::int32_t spacing, DeviceView& deviceView) const;
	void AddEntireDeviceViewIfMissing(const nlohmann::json& settings, const nlohmann::json& device);

private:
	ResizeMap mZoneResize;
	std::uint32_t mVirtualLedCount = 0;
	bool mHadDefaults = false;
	std::vector<std::uint32_t> mSkipLedIds;
	const char* mZoneSource = "defaults"; // for the diagnostic log only
	RGBController* mController;
	std::function<std::string(const std::string&)> mImageHasher;
	std::function<std::string(const std::string&)> mDeviceHasher;
	DeviceInfo mDeviceInfo;
	DeviceViews mDeviceViews;
};





#include "CorsairPluginDevice.h"
#include "RGBController.h"
#include "CUESDKDevice.h"
#include "PluginLog.h"

#include <json/json.hpp>
#include <sstream>
#include <algorithm>

#define _USE_MATH_DEFINES
#include <math.h>

using json = nlohmann::json;

int deviceNum = 0; //We need to set a different device type for each device, otherwise the lighting effects will be applied to all devices at once

cue::dev::plugin::DeviceInfo* CorsairPluginDevice::CreateDeviceInfo()
{
	cue::dev::plugin::DeviceInfo* deviceInfo = new cue::dev::plugin::DeviceInfo;
	deviceInfo->deviceName = _strdup(mDeviceInfo.deviceName.c_str());
	deviceInfo->deviceId = _strdup(mDeviceInfo.deviceId.c_str());

	//Here we set the device type based on the variable we set above
	//For each connected device, the variable will be incremented by 1
	//This limits the maximum number of devices to all the devices types which we can use to control the lights
	//After testing, 2 device types can be controlled individually: CDT_Mouse and CDT_Keyboard
	//Headset and MouseMat can be used to control the lights, but only with the "lighting sync" option (e.g all devices will have the same lighting effects)
	//The other device types don't seem to work, as the lights can't be controlled when using them

	/*

	if (deviceNum == 0) {
		deviceInfo->deviceType = cue::dev::plugin::DeviceType::CDT_Keyboard;
		deviceNum++;
		if (IgnoreMouse) {
			deviceNum++;
		}
	}
	else if (deviceNum == 1) {
		deviceInfo->deviceType = cue::dev::plugin::DeviceType::CDT_Mouse;
		deviceNum++;
	}
	else if (deviceNum == 2) {
		deviceInfo->deviceType = cue::dev::plugin::DeviceType::CDT_Headset;
		deviceNum++;
	}
	else {
		deviceInfo->deviceType = cue::dev::plugin::DeviceType::CDT_MouseMat;
	}

	//This doesn't work, as said above, when you set all the device types to the same value, the lighting effects will be applied to all devices at once

	*/

	deviceInfo->deviceType = cue::dev::plugin::DeviceType::CDT_Keyboard; // We are using keyboard because it treats the polys as buttons and doesn't litter the screen with key buttons
	
	deviceInfo->numberOfDeviceView = static_cast<std::int32_t>(mDeviceViews.size());
	if (mDeviceInfo.thumbnail.size())
	{
		deviceInfo->thumbnail = new cue::dev::plugin::Image;
		deviceInfo->thumbnail->path = _strdup(mDeviceInfo.thumbnail.c_str());
		deviceInfo->thumbnail->hash = mImageHasher ? _strdup(mImageHasher(mDeviceInfo.thumbnail).c_str()) : _strdup("");
	}
	else
	{
		deviceInfo->thumbnail = nullptr;
	}

	if (mDeviceInfo.promo.size())
	{
		deviceInfo->promoImage = new cue::dev::plugin::Image;
		deviceInfo->promoImage->path = _strdup(mDeviceInfo.promo.c_str());
		deviceInfo->promoImage->hash = mImageHasher ? _strdup(mImageHasher(mDeviceInfo.promo).c_str()) : _strdup("");
	}
	else
	{
		deviceInfo->promoImage = nullptr;
	}

	deviceInfo->ledPositions = new cue::dev::plugin::LedPositions;

	std::int32_t totalLEDs = 0;
	for (const auto& zone : mDeviceInfo.zones)
	{
		totalLEDs += static_cast<std::int32_t>(zone.second.ledData.size());
	}

	deviceInfo->ledPositions->numberOfLed = totalLEDs;
	deviceInfo->ledPositions->ledPosition = new cue::dev::plugin::LedPosition[totalLEDs];

	for (std::int32_t i = 0; i < totalLEDs; ++i)
	{
		auto& led = deviceInfo->ledPositions->ledPosition[i];
		led.ledId = CorsairLedId::CLI_Invalid;
		led.unk04 = 0;
		led.unk18 = 0;
		led.unk1C = 0;
		led.x = 0;
		led.y = 0;
	}

	std::int32_t index = 0;
	for (const auto& zone : mDeviceInfo.zones)
	{
		for (const auto& led : zone.second.ledData)
		{
			auto& ledPosition = deviceInfo->ledPositions->ledPosition[index];
			ledPosition.ledId = static_cast<CorsairLedId>(led.first);
			ledPosition.x = led.second.x;
			ledPosition.y = led.second.y;
			index++;
		}
	}

	return deviceInfo;
}

cue::dev::plugin::DeviceView* CorsairPluginDevice::CreateDeviceView(std::int32_t index)
{
	if (static_cast<size_t>(index) < mDeviceViews.size())
	{
		auto viewIt = mDeviceViews.begin();
		std::advance(viewIt, index);
		auto& view = viewIt->second;

		cue::dev::plugin::DeviceView* deviceView = new cue::dev::plugin::DeviceView;
		if (view.image.size())
		{
			deviceView->view = new cue::dev::plugin::Image;
			deviceView->view->path = _strdup(view.image.c_str());
			deviceView->view->hash = mImageHasher ? _strdup(mImageHasher(view.image).c_str()) : _strdup("");
		}
		else
		{
			deviceView->view = nullptr;
		}

		if (view.mask.size())
		{
			deviceView->mask = new cue::dev::plugin::Image;
			deviceView->mask->path = _strdup(view.mask.c_str());
			deviceView->mask->hash = mImageHasher ? _strdup(mImageHasher(view.mask).c_str()) : _strdup("");
		}
		else
		{
			deviceView->mask = nullptr;
		}

		deviceView->ledView = new cue::dev::plugin::LedViews;
		deviceView->ledView->numberOfLed = static_cast<std::int32_t>(view.drawPath.size());
		deviceView->ledView->view = new cue::dev::plugin::LedView[view.drawPath.size()];

		std::int32_t index = 0;
		for (auto& led : view.drawPath)
		{
			auto& ledAppearance = deviceView->ledView->view[index];
			ledAppearance.ledId = static_cast<CorsairLedId>(led.first);
			ledAppearance.path = _strdup(led.second.c_str());
			ledAppearance.appearance = cue::dev::plugin::ZoneAppearance::SVG_Path;
			ledAppearance.text = nullptr;
			index++;
		}
		deviceView->actionZones = nullptr;

		return deviceView;
	}

	return nullptr;
}

void CorsairPluginDevice::DestroyDeviceInfo(cue::dev::plugin::DeviceInfo* deviceInfo)
{
	if (deviceInfo->ledPositions)
	{
		if (deviceInfo->ledPositions->ledPosition)
		{
			delete[] deviceInfo->ledPositions->ledPosition;
		}

		delete deviceInfo->ledPositions;
	}

	if (deviceInfo->promoImage)
	{
		if (deviceInfo->promoImage->hash)
		{
			free(deviceInfo->promoImage->hash);
		}
		if (deviceInfo->promoImage->path)
		{
			free(deviceInfo->promoImage->path);
		}

		delete deviceInfo->promoImage;
	}

	if (deviceInfo->thumbnail)
	{
		if (deviceInfo->thumbnail->hash)
		{
			free(deviceInfo->thumbnail->hash);
		}

		if (deviceInfo->thumbnail->path)
		{
			free(deviceInfo->thumbnail->path);
		}

		delete deviceInfo->thumbnail;
	}

	if (deviceInfo->deviceId)
	{
		free(deviceInfo->deviceId);
	}

	if (deviceInfo->deviceName)
	{
		free(deviceInfo->deviceName);
	}

	delete deviceInfo;
}

void CorsairPluginDevice::DestroyDeviceView(cue::dev::plugin::DeviceView* deviceView)
{
	if (deviceView->ledView)
	{
		if (deviceView->ledView->view)
		{
			for (std::int32_t i = 0; i < deviceView->ledView->numberOfLed; ++i)
			{
				if (deviceView->ledView->view[i].path)
				{
					free(deviceView->ledView->view[i].path);
				}
				if (deviceView->ledView->view[i].text)
				{
					free(deviceView->ledView->view[i].text);
				}
			}

			delete[] deviceView->ledView->view;
		}

		delete deviceView->ledView;
	}

	if (deviceView->mask)
	{
		if (deviceView->mask->hash)
		{
			free(deviceView->mask->hash);
		}

		if (deviceView->mask->path)
		{
			free(deviceView->mask->path);
		}

		delete deviceView->mask;
	}

	if (deviceView->view)
	{
		if (deviceView->view->hash)
		{
			free(deviceView->view->hash);
		}

		if (deviceView->view->path)
		{
			free(deviceView->view->path);
		}
		delete deviceView->view;
	}

	delete deviceView;
}

bool CorsairPluginDevice::ReadFromJson(const nlohmann::json& settings, const nlohmann::json& devices, bool clear)
{
	if (clear)
	{
		mDeviceInfo.zones.clear();
		mDeviceInfo.ledMapping.clear();
		mDeviceViews.clear();
		mZoneResize.clear();
	}
	mVirtualLedCount = 0;
	try
	{
		GetDeviceInfoFromJson(settings, devices);
		GetDeviceViewFromJson(settings, devices);

	}
	catch (const std::exception& e)
	{
		PluginLog::Write("  ERROR while reading json for this device: %s", e.what());
		return false;
	}
	catch (...)
	{
		PluginLog::Write("  ERROR while reading json for this device (unknown)");
		return false;
	}

	return true;
}

std::uint32_t CorsairPluginDevice::GetMaxLedId() const
{
	std::uint32_t maxId = mIdOffset;
	for (const auto& zone : mDeviceInfo.zones)
	{
		if (!zone.second.ledData.empty())
		{
			maxId = (std::max)(maxId, zone.second.ledData.rbegin()->first);
		}
	}
	return maxId;
}

bool CorsairPluginDevice::HasInconsistentLedList() const
{
	return mController->leds.size() != mController->colors.size();
}

std::size_t CorsairPluginDevice::GetSendableColorCount() const
{
	std::size_t colorCount = mController->colors.size();
	if (mController->server_color_count > 0 && mController->server_color_count < colorCount)
	{
		colorCount = mController->server_color_count; // colors beyond this are never sent to OpenRGB
	}
	return colorCount;
}

namespace
{
	std::string Trim(const std::string& s)
	{
		const char* whitespace = " \t\r\n";
		const auto first = s.find_first_not_of(whitespace);
		if (first == std::string::npos)
		{
			return std::string();
		}
		return s.substr(first, s.find_last_not_of(whitespace) - first + 1);
	}

	bool EqualsNoCase(const std::string& a, const std::string& b)
	{
		return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y)
		{
			return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
		});
	}

	// "0-11,14,16-19" instead of every single index
	std::string FormatIndexList(const std::vector<std::uint32_t>& indices)
	{
		std::string out;
		for (std::size_t i = 0; i < indices.size();)
		{
			std::size_t j = i;
			while (j + 1 < indices.size() && indices[j + 1] == indices[j] + 1)
			{
				++j;
			}
			out += (out.empty() ? "" : ",") + std::to_string(indices[i]);
			if (j > i)
			{
				out += "-" + std::to_string(indices[j]);
			}
			i = j + 1;
		}
		return out;
	}
}

bool CorsairPluginDevice::ResolveZone(const json& spec, std::uint32_t& zoneKey) const
{
	if (spec.is_number())
	{
		const auto index = spec.get<std::int64_t>();
		if (index < 0 || static_cast<std::size_t>(index) >= mController->zones.size())
		{
			return false;
		}
		zoneKey = static_cast<std::uint32_t>(index);
		return true;
	}

	if (!spec.is_string())
	{
		return false;
	}

	const std::string wanted = spec.get<std::string>();

	// 1. Exact name
	for (std::size_t z = 0; z < mController->zones.size(); ++z)
	{
		if (mController->zones[z].name == wanted)
		{
			zoneKey = static_cast<std::uint32_t>(z);
			return true;
		}
	}

	// 2. Same name, ignoring case and surrounding whitespace. Whole names only: a substring
	//    match would e.g. let "Entire Device" hit "Center fan".
	const std::string trimmed = Trim(wanted);
	for (std::size_t z = 0; z < mController->zones.size(); ++z)
	{
		if (EqualsNoCase(Trim(mController->zones[z].name), trimmed))
		{
			zoneKey = static_cast<std::uint32_t>(z);
			return true;
		}
	}

	// 3. OpenRGB's GUI shows "Entire Device" ("All Zones" in older versions) above the real zones,
	//    but it's not a zone the SDK reports, so it has to be handled here.
	if (EqualsNoCase(trimmed, "Entire Device") || EqualsNoCase(trimmed, "All Zones"))
	{
		zoneKey = kEntireDeviceZone;
		return true;
	}

	return false;
}

std::string CorsairPluginDevice::ListZoneNames() const
{
	std::string names;
	for (std::size_t z = 0; z < mController->zones.size(); ++z)
	{
		names += (names.empty() ? "\"" : ", \"") + mController->zones[z].name + "\"";
	}
	return names.empty() ? std::string("no zones") : names;
}

std::uint32_t CorsairPluginDevice::MakeLedId(std::uint32_t relativeId) const
{
	std::uint32_t id = mIdOffset + relativeId;
	for (auto skip : mSkipLedIds) // sorted ascending, so each skipped id pushes the result past it
	{
		if (skip > mIdOffset && skip <= id)
		{
			++id;
		}
	}
	return id;
}

std::uint32_t CorsairPluginDevice::NextVirtualLedId()
{
	// After all real LEDs of the device, so it can't collide with any zone's ids
	return MakeLedId(static_cast<std::uint32_t>(mController->leds.size()) + 1 + mVirtualLedCount++);
}

bool CorsairPluginDevice::MapEntireDevice(const char* reason)
{
	const std::size_t colorCount = GetSendableColorCount();
	if (colorCount == 0)
	{
		PluginLog::Write("  [%s] %s: Entire Device skipped, OpenRGB reports no LEDs for this device", mZoneSource, reason);
		return false;
	}

	if (mDeviceInfo.zones.count(kEntireDeviceZone))
	{
		PluginLog::Write("  [%s] %s: Entire Device is already mapped, ignored", mZoneSource, reason);
		return true;
	}

	std::vector<std::uint32_t> indices;
	for (std::size_t i = 0; i < colorCount; ++i)
	{
		indices.push_back(static_cast<std::uint32_t>(i));
	}

	// One iCUE LED drives every OpenRGB LED of the device, the same as picking "Entire Device" in
	// OpenRGB. All LEDs always get the same color, whatever zones the driver reports. That matters
	// for cards like the Gigabyte RX 9070 XT, whose driver reports 4 zones for a single physical LED:
	// different colors on those zones make the LED flicker between them.
	auto& zoneData = mDeviceInfo.zones[kEntireDeviceZone];
	const std::uint32_t ledId = NextVirtualLedId();
	auto& mapping = mDeviceInfo.ledMapping[ledId];
	mapping.first = kEntireDeviceZone;
	mapping.second = indices;
	zoneData.ledData[ledId] = LEDData{ 1.0 + mPositionOffsetX, 0.0 };

	// Padding LED (no mapping), see ReadZonesFromJson
	zoneData.ledData[NextVirtualLedId()] = LEDData{ 1.0 + mPositionOffsetX, 2.0 };

	PluginLog::Write("  [%s] %s -> ENTIRE DEVICE: iCUE LED id %u sets all %d OpenRGB LED(s) (index %s) to one color",
		mZoneSource, reason, ledId, (int)indices.size(), FormatIndexList(indices).c_str());
	return true;
}

void CorsairPluginDevice::LogLedCoverage() const
{
	const std::size_t colorCount = GetSendableColorCount();
	if (colorCount == 0 || mDeviceInfo.ledMapping.empty())
	{
		return;
	}

	std::vector<int> drivenBy(colorCount, 0);
	for (const auto& mapping : mDeviceInfo.ledMapping)
	{
		for (auto index : mapping.second.second)
		{
			if (index < colorCount)
			{
				drivenBy[index]++;
			}
		}
	}

	std::vector<std::uint32_t> undriven;
	std::vector<std::uint32_t> doubled;
	for (std::size_t i = 0; i < colorCount; ++i)
	{
		if (drivenBy[i] == 0)
		{
			undriven.push_back(static_cast<std::uint32_t>(i));
		}
		else if (drivenBy[i] > 1)
		{
			doubled.push_back(static_cast<std::uint32_t>(i));
		}
	}

	if (!undriven.empty())
	{
		// Every update sends the whole color buffer, so these LEDs get their old color re-sent next
		// to the new colors. On drivers where several "zones" are really one LED (Gigabyte GPUs),
		// the LED then flickers between old and new color, or never shows the iCUE color at all.
		PluginLog::Write("  WARNING: %d of %d OpenRGB LED(s) are not controlled by iCUE (index %s) and keep their current color. "
			"On some devices (e.g. Gigabyte GPUs) this causes flicker. Add the missing zones, or use {\"Zone\": \"Entire Device\"}",
			(int)undriven.size(), (int)colorCount, FormatIndexList(undriven).c_str());
	}
	if (!doubled.empty())
	{
		PluginLog::Write("  WARNING: OpenRGB LED(s) %s are controlled by more than one iCUE LED (e.g. \"Entire Device\" together with "
			"other zones), they can flicker between the colors", FormatIndexList(doubled).c_str());
	}
}

std::vector<std::uint32_t> CorsairPluginDevice::GetZoneColorIndices(std::int32_t zoneIndex) const
{
	std::vector<std::uint32_t> indices;
	const auto& zone = mController->zones[zoneIndex];
	const std::size_t colorCount = GetSendableColorCount();

	if (!HasInconsistentLedList())
	{
		// Normal case: a zone's LEDs are the contiguous range starting at start_idx
		for (std::uint32_t i = 0; i < zone.leds_count; ++i)
		{
			if (zone.start_idx + i < colorCount)
			{
				indices.push_back(zone.start_idx + i);
			}
		}
		return indices;
	}

	// Some OpenRGB drivers (e.g. MSI Mystic Light) report zones that don't exist in their LED list,
	// so start_idx points at the wrong LED (MS-7B93: 11 colors, 8 LEDs, zone "PIPE1" says index 4
	// but LED 1 is "PIPE1"). OpenRGB addresses colors by the LED list, so find the zone's LEDs by
	// name there: "PIPE1" matches "PIPE1", "ONBOARD" matches "ONBOARD LED 1".."ONBOARD LED 6".
	const std::string prefix = zone.name + " ";
	for (std::size_t l = 0; l < mController->leds.size() && l < colorCount; ++l)
	{
		const std::string& ledName = mController->leds[l].name;
		if (ledName == zone.name || ledName.compare(0, prefix.size(), prefix) == 0)
		{
			indices.push_back(static_cast<std::uint32_t>(l));
		}
	}
	return indices;
}

bool CorsairPluginDevice::ReadZonesFromJson(const json& zone)
{
	if (!zone.is_object() || !zone.contains("Zone"))
	{
		PluginLog::Write("  [%s] Zone entry without a \"Zone\" key ignored: %s", mZoneSource, zone.dump().c_str());
		return false;
	}

	const std::string zoneSpec = zone["Zone"].dump();

	std::uint32_t zoneKey = 0;
	if (!ResolveZone(zone["Zone"], zoneKey))
	{
		PluginLog::Write("  [%s] Zone %s: NOT FOUND on this device. OpenRGB reports %s. Use one of those names (case doesn't matter), "
			"a zone index, or \"Entire Device\" for all LEDs", mZoneSource, zoneSpec.c_str(), ListZoneNames().c_str());
		return false;
	}

	if (zoneKey == kEntireDeviceZone)
	{
		if (zone.contains("LEDs") || zone.contains("Size"))
		{
			PluginLog::Write("  [%s] Zone %s: \"LEDs\" and \"Size\" don't apply to the whole device and are ignored", mZoneSource, zoneSpec.c_str());
		}
		return MapEntireDevice(("Zone " + zoneSpec).c_str());
	}

	const std::int32_t zoneIndex = static_cast<std::int32_t>(zoneKey);

	if (zone.contains("Size"))
	{
		std::uint32_t newSize = zone["Size"];
		if (mController->zones[zoneIndex].leds_count != newSize)
		{
			mZoneResize[zoneIndex] = newSize;
		}
	}

	// The color index of every LED in this zone, as OpenRGB actually addresses them
	const std::vector<std::uint32_t> colorIndices = GetZoneColorIndices(zoneIndex);

	if (colorIndices.empty())
	{
		PluginLog::Write("  [%s] Zone %s (zone %d \"%s\"): skipped, no LEDs%s", mZoneSource, zoneSpec.c_str(),
			zoneIndex, mController->zones[zoneIndex].name.c_str(),
			HasInconsistentLedList() ? " with this name in OpenRGB's LED list" : " reported by OpenRGB");
		return false;
	}

	const std::string indexList = FormatIndexList(colorIndices);
	PluginLog::Write("  [%s] Zone %s -> zone %d \"%s\", %d LED(s) at OpenRGB LED index %s%s", mZoneSource, zoneSpec.c_str(), zoneIndex,
		mController->zones[zoneIndex].name.c_str(), (int)colorIndices.size(), indexList.c_str(),
		zone.contains("LEDs") ? ", using the \"LEDs\" list from the json" : "");

	if (zone.contains("LEDs"))
	{
		if (!zone["LEDs"].is_array() || zone["LEDs"].empty())
		{
			PluginLog::Write("  [%s] Zone %s: \"LEDs\" is empty or not a list, no LEDs added for this zone", mZoneSource, zoneSpec.c_str());
		}
		if (zone["LEDs"].is_array())
		{
			for (const auto& led : zone["LEDs"])
			{
				std::uint32_t ledId = led["Id"] + mIdOffset;
				std::uint32_t indexInZone = led.value<std::uint32_t>("Index", 0);
				if (indexInZone >= colorIndices.size())
				{
					PluginLog::Write("  [%s] Zone %s: LED Id %d has Index %u, but the zone only has %d LED(s) - ignored",
						mZoneSource, zoneSpec.c_str(), (int)led["Id"], indexInZone, (int)colorIndices.size());
					continue;
				}

				auto& ledData = mDeviceInfo.zones[zoneIndex].ledData[ledId];

				auto& ledMapping = mDeviceInfo.ledMapping[ledId];
				ledMapping.first = zoneIndex;
				ledMapping.second.assign(1, colorIndices[indexInZone]);

				if (led.contains("Position") && led["Position"].is_array())
				{
					ledData.x = led["Position"][0] + mPositionOffsetX;
					ledData.y = led["Position"][1];
				}
			}
		}
	}
	else
	{
		std::uint32_t multiplier = zone.value<std::uint32_t>("Multiplier", 1);

		std::function<void(LEDData&, std::uint32_t, std::uint32_t, std::uint32_t)> patternFunc = [offsetX = mPositionOffsetX](LEDData& ledData, std::uint32_t led, std::uint32_t count, std::uint32_t multiplier)
		{
			ledData.x = (std::sin(2 * M_PI * (led + 1) / count) + 1) * multiplier + offsetX;
			ledData.y = (std::cos(2 * M_PI * (led + 1) / count) + 1) * multiplier;
		};

		if (zone.contains("Pattern"))
		{
			if (zone["Pattern"] == "LinearX")
			{
				patternFunc = [offsetX = mPositionOffsetX](LEDData& ledData, std::uint32_t led, std::uint32_t count, std::uint32_t multiplier)
				{
					ledData.x = ((double)led / (double)count) * multiplier + offsetX;
					ledData.y = 0.0;
				};
			}
			else if (zone["Pattern"] == "LinearY")
			{
				patternFunc = [offsetX = mPositionOffsetX](LEDData& ledData, std::uint32_t led, std::uint32_t count, std::uint32_t multiplier)
				{
						//ledData.x = 0.0;
					ledData.x = offsetX;
					ledData.y = ((double)led / (double)count) * multiplier ;
				};
			}
		}

		std::uint32_t ledCount = static_cast<std::uint32_t>(colorIndices.size());

		constexpr std::uint32_t kMinReportedLeds = 2; // pad sparse devices so iCUE doesn't treat them as a "simple accessory"
		std::uint32_t reportedCount = std::max(ledCount, kMinReportedLeds);

		for (std::uint32_t led = 0; led < reportedCount; ++led)
		{
			if (led < ledCount)
			{
				// Same id as before (start_idx + led + 1) for devices whose LED list is consistent
				std::uint32_t ledId = MakeLedId(colorIndices[led] + 1); // Plus one because 0 is invalid key
				auto& ledData = mDeviceInfo.zones[zoneIndex].ledData[ledId];
				auto& ledMapping = mDeviceInfo.ledMapping[ledId];
				ledMapping.first = zoneIndex;
				ledMapping.second.assign(1, colorIndices[led]); // absolute OpenRGB color index
				patternFunc(ledData, led, reportedCount, multiplier);
			}
			else
			{
				// Padding LED: only exists so iCUE doesn't treat the device as a "simple accessory".
				// It gets an id after all real LEDs of the device (so it can't collide with the next
				// zone) and no mapping, so iCUE can't write a second, different color onto the real
				// LED and make it flicker between the two.
				std::uint32_t ledId = NextVirtualLedId();
				auto& ledData = mDeviceInfo.zones[zoneIndex].ledData[ledId];
				patternFunc(ledData, led, reportedCount, multiplier);
			}
		}
	}

	return true;
}

bool CorsairPluginDevice::HasLeds() const
{
	for (const auto& zone : mDeviceInfo.zones)
	{
		if (!zone.second.ledData.empty())
		{
			return true;
		}
	}
	return false;
}

void CorsairPluginDevice::ApplyDefaultsFromJson(const json& settings)
{
	auto deviceTypeName = device_type_to_str(mController->type);
	if (settings.contains("Defaults"))
	{
		const auto& defaults = settings["Defaults"];
		if (defaults.contains(deviceTypeName))
		{
			const auto& deviceDefault = defaults[deviceTypeName];
			mZoneSource = "defaults";
			mHadDefaults = true;

			mDeviceInfo.thumbnail = deviceDefault.value("Thumbnail", std::string());
			mDeviceInfo.promo = deviceDefault.value("Image", std::string());

			if (deviceDefault.contains("Zones") && deviceDefault["Zones"].is_array())
			{
				for (const auto& zone : deviceDefault["Zones"])
				{
					ReadZonesFromJson(zone);
				}
			}
		}
		else
		{
			PluginLog::Write("  [defaults] settings.json has no defaults for device type \"%s\"", deviceTypeName.c_str());
		}
	}
}

void CorsairPluginDevice::GetDeviceInfoFromJson(const json& settings, const json& devices)
{
	mDeviceInfo.deviceName = mController->name;
	mDeviceInfo.deviceId = mDeviceHasher ? mDeviceHasher(mController->location) : mController->location;
	mHadDefaults = false;
	const bool fallbackEnabled = settings.value("FallbackToDefaults", true);

	ApplyDefaultsFromJson(settings);

	json device;
	for (const auto& deviceObject : devices)
	{
		if (!deviceObject.is_object())
		{
			continue;
		}

		// Match device by location
		if (deviceObject.contains("Location") && mController->location == deviceObject["Location"])
		{
			PluginLog::Write("  devices.json entry matched by Location");
			// Allow the device to be renamed if the Location is specified
			if (deviceObject.contains("Name"))
			{
				mDeviceInfo.deviceName = deviceObject["Name"];
			}
			device = deviceObject;
			break;
		}

		// Match device by name
		if (deviceObject.contains("Name") && mDeviceInfo.deviceName == deviceObject["Name"])
		{
			PluginLog::Write("  devices.json entry matched by Name");
			device = deviceObject;
			break;
		}
	}

	if (!device.is_object())
	{
		PluginLog::Write("  No devices.json entry matches this device (Name must be exactly \"%s\"), using defaults only", mController->name.c_str());
		if (!HasLeds())
		{
			if (mHadDefaults && fallbackEnabled)
			{
				mZoneSource = "fallback";
				MapEntireDevice("FALLBACK, the defaults from settings.json gave no usable LEDs");
			}
			else
			{
				PluginLog::Write("  No LEDs configured, iCUE can't control this device. To control it, add a devices.json entry like "
					"{\"Name\": \"%s\", \"Zones\": [{\"Zone\": \"Entire Device\"}]}", mController->name.c_str());
			}
		}
		LogLedCoverage();
		return;
	}

	mZoneSource = "devices.json";
	bool entryFailed = false;
	try
	{
		if (device.contains("InheritDefault"))
		{
			if (!device["InheritDefault"])
			{
				PluginLog::Write("  [devices.json] InheritDefault is false, default zones removed");
				mDeviceInfo.zones.clear();
				mDeviceInfo.ledMapping.clear();
				mZoneResize.clear();
				mVirtualLedCount = 0;
			}
		}

		if (device.contains("Thumbnail"))
		{
			mDeviceInfo.thumbnail = device["Thumbnail"];
		}

		if (device.contains("Image"))
		{
			mDeviceInfo.promo = device["Image"];
		}

		if (device.contains("Zones") && device["Zones"].is_array())
		{
			for (const auto& zone : device["Zones"])
			{
				ReadZonesFromJson(zone);
			}
		}
	}
	catch (const std::exception& e)
	{
		PluginLog::Write("  [devices.json] ERROR in entry: %s", e.what());
		entryFailed = true;
	}

	if (!(device.contains("Zones") && device["Zones"].is_array()))
	{
		PluginLog::Write("  [devices.json] entry has no \"Zones\" list");
	}

	// The devices.json entry matched this device but left it unusable (broken entry, or no zone
	// produced any LED, e.g. wrong zone name or an empty "LEDs" list). A device without LEDs
	// can't be controlled in iCUE, so drive the whole device instead. This used to fall back to
	// the settings.json defaults, but those only cover part of many devices (GPU default = zone 0),
	// and the LEDs left out made Gigabyte GPUs flicker.
	// Entries where only some zones fail are kept as they are (LogLedCoverage warns about the rest).
	if ((entryFailed || !HasLeds()) && fallbackEnabled)
	{
		mDeviceInfo.zones.clear();
		mDeviceInfo.ledMapping.clear();
		mZoneResize.clear();
		mVirtualLedCount = 0;
		mZoneSource = "fallback";
		MapEntireDevice("FALLBACK, the devices.json entry gave no usable LEDs");
	}
	else if (entryFailed)
	{
		// Previous behaviour: a broken entry hides the device
		throw std::runtime_error("Invalid devices.json entry");
	}

	LogLedCoverage();
}

void CorsairPluginDevice::ReadViewFromJson(const json& view, DeviceView& deviceView)
{
	deviceView.image = view["Image"];
	if (view.contains("Mask"))
	{
		deviceView.mask = view["Mask"];
	}

	if (view.contains("PolyGenerator"))
	{
		auto& polyGenerator = view["PolyGenerator"];
		if (polyGenerator.contains("Rect") && polyGenerator.contains("Spacing") && polyGenerator.contains("Zone"))
		{
			std::uint32_t zoneKey = 0;
			auto& rect = polyGenerator["Rect"];
			if (ResolveZone(polyGenerator["Zone"], zoneKey) && rect.is_array() && rect.size() == 4)
			{
				GeneratePolys(zoneKey, rect[0].get<std::int32_t>(), rect[1].get<std::int32_t>(), rect[2].get<std::int32_t>(),
					rect[3].get<std::int32_t>(), polyGenerator["Spacing"].get<std::int32_t>(), deviceView);
			}
		}
	}
	else if (view.contains("Polygons") && view["Polygons"].is_array())
	{
		for (const auto& polygon : view["Polygons"])
		{
			deviceView.drawPath[polygon["Id"]] = polygon["Path"];
		}
	}
}

void CorsairPluginDevice::GeneratePolys(std::uint32_t zoneKey, std::int32_t left, std::int32_t top, std::int32_t right, std::int32_t bottom,
	std::int32_t spacing, DeviceView& deviceView) const
{
	auto it = mDeviceInfo.zones.find(zoneKey);
	if (it == mDeviceInfo.zones.end() || it->second.ledData.empty())
	{
		return;
	}

	const std::int32_t ledZoneCount = static_cast<std::int32_t>(it->second.ledData.size());
	const std::int32_t totalSpacing = (ledZoneCount - 1) * spacing;
	const std::int32_t totalWidth = right - left;
	const std::int32_t totalHeight = bottom - top;
	const std::int32_t rectWidth = std::abs(totalWidth - totalSpacing) / ledZoneCount;

	for (const auto& led : it->second.ledData)
	{
		std::ostringstream stringStream;
		stringStream << "M " << left << " " << top << " L " << (left + rectWidth) << " " << top << " L " << (left + rectWidth) << " " << (top + totalHeight) << " L " << left << " " << (top + totalHeight) << " Z";
		deviceView.drawPath[led.first] = stringStream.str();
		left += rectWidth + spacing;
	}
}

void CorsairPluginDevice::AddEntireDeviceViewIfMissing(const json& deviceDefault, const json& device)
{
	auto zoneIt = mDeviceInfo.zones.find(kEntireDeviceZone);
	if (zoneIt == mDeviceInfo.zones.end())
	{
		return;
	}

	for (const auto& view : mDeviceViews)
	{
		for (const auto& led : zoneIt->second.ledData)
		{
			if (view.second.drawPath.count(static_cast<std::int32_t>(led.first)))
			{
				return; // the json already has a view for it
			}
		}
	}

	// Typically the fallback case: the json's views point at zones that weren't found. Reuse the
	// image and rectangle of the first PolyGenerator view (device entry first, then defaults),
	// otherwise the first image at all, so the LED can still be clicked in iCUE.
	std::string image;
	std::string firstImage;
	std::int32_t rect[4] = { 0, 0, 300, 30 };
	std::int32_t spacing = 5;
	bool found = false;
	for (const json* owner : { &device, &deviceDefault })
	{
		if (found || !owner->is_object() || !owner->contains("Views") || !(*owner)["Views"].is_array())
		{
			continue;
		}
		for (const auto& view : (*owner)["Views"])
		{
			if (!view.is_object() || !view.contains("Image") || !view["Image"].is_string())
			{
				continue;
			}
			if (firstImage.empty())
			{
				firstImage = view["Image"].get<std::string>();
			}
			if (view.contains("PolyGenerator") && view["PolyGenerator"].is_object())
			{
				const auto& polyGenerator = view["PolyGenerator"];
				if (polyGenerator.contains("Rect") && polyGenerator["Rect"].is_array() && polyGenerator["Rect"].size() == 4)
				{
					image = view["Image"].get<std::string>();
					for (int i = 0; i < 4; ++i)
					{
						rect[i] = polyGenerator["Rect"][i].get<std::int32_t>();
					}
					spacing = polyGenerator.value("Spacing", 5);
					found = true;
					break;
				}
			}
		}
	}
	if (!found)
	{
		image = firstImage;
	}

	const std::int32_t viewIndex = mDeviceViews.empty() ? 0 : mDeviceViews.rbegin()->first + 1;
	DeviceView& view = mDeviceViews[viewIndex];
	view.image = image;
	GeneratePolys(kEntireDeviceZone, rect[0], rect[1], rect[2], rect[3], spacing, view);
	PluginLog::Write("  [views] No view showed the Entire Device LED, added view %d (image \"%s\", rect [%d, %d, %d, %d])",
		viewIndex, image.c_str(), rect[0], rect[1], rect[2], rect[3]);
}

bool CorsairPluginDevice::GetDeviceViewFromJson(const json& settings, const json& devices)
{
	// Device views used to be skipped entirely when settings.json had no defaults for the device
	// type (e.g. DRAM), so only the default views are optional now.
	auto deviceTypeName = device_type_to_str(mController->type);
	json deviceDefault;
	if (settings.contains("Defaults") && settings["Defaults"].contains(deviceTypeName))
	{
		deviceDefault = settings["Defaults"][deviceTypeName];
	}

	if (deviceDefault.is_object())
	{
		if (deviceDefault.contains("Views") && deviceDefault["Views"].is_array())
		{
			for (std::size_t i = 0; i < deviceDefault["Views"].size(); ++i)
			{
				ReadViewFromJson(deviceDefault["Views"][i], mDeviceViews[static_cast<std::int32_t>(i)]);
			}
		}
	}

	json device;
	for (const auto& deviceObject : devices)
	{
		// Match device by location
		if (deviceObject.contains("Location") && mController->location == deviceObject["Location"])
		{
			device = deviceObject;
			break;
		}

		// Match device by name
		if (deviceObject.contains("Name") && mDeviceInfo.deviceName == deviceObject["Name"])
		{
			device = deviceObject;
			break;
		}
	}

	if (device.is_object())
	{
		if (device.contains("InheritDefault"))
		{
			if (!device["InheritDefault"])
			{
				mDeviceViews.clear();
			}
		}

		for (std::size_t i = 0; device.contains("Views") && device["Views"].is_array() && i < device["Views"].size(); ++i)
		{
			ReadViewFromJson(device["Views"][i], mDeviceViews[static_cast<std::int32_t>(i)]);
		}
	}

	// Views pointing at zones that weren't found end up empty and are removed below; make sure the
	// whole-device LED (explicit or fallback) still has something to click on.
	AddEntireDeviceViewIfMissing(deviceDefault, device);

	for (auto it = mDeviceViews.begin(); it != mDeviceViews.end();)
	{
		if (!it->second.drawPath.size())
		{
			it = mDeviceViews.erase(it);
			continue;
		}
		++it;
	}

	return true;
}


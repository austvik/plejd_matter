#pragma once

#include <errno.h>
#include <stdint.h>

#include <lib/support/CHIPMem.h>
#include <platform/PlatformManager.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "plejd_light_provider.h"
#include "plejd_scene_provider.h"
#include "plejd_thermostat_provider.h"

namespace PlejdMatter {

struct OutputUpdate {
	uint8_t address;
	bool on;
	uint8_t level;
	bool updateLevel;
	bool updateReachability;
	bool reachable;
	bool updateColorTemperature;
	uint16_t colorTemperatureMireds;
	bool updateThermostat;
	int16_t localTemperatureCenti;
	bool localTemperatureKnown;
	int16_t heatingSetpointCenti;
	uint8_t thermostatMode;
	bool heatingKnown;
	bool heating;
	bool updateScene;
	uint8_t sceneIndex;
	bool sceneActive;
};

class UpdateRouter {
public:
	static constexpr size_t kAddressCount = 256;
	static constexpr size_t kSceneCount = 256;

	UpdateRouter(PlejdOnOffProvider *(&lights)[kAddressCount],
		     PlejdThermostatProvider *(&thermostats)[kAddressCount],
		     PlejdSceneProvider *(&scenes)[kSceneCount])
		: mLights(lights), mThermostats(thermostats), mScenes(scenes)
	{
	}

	int ScheduleUpdate(const OutputUpdate &update)
	{
		auto *context = chip::Platform::New<Context>(Context{ this, update });
		if (context == nullptr) {
			LOG_ERR("Matter state update allocation failed");
			return -ENOMEM;
		}

		CHIP_ERROR err = chip::DeviceLayer::PlatformMgr().ScheduleWork(
			ApplyUpdate, reinterpret_cast<intptr_t>(context));
		if (err != CHIP_NO_ERROR) {
			chip::Platform::Delete(context);
			LOG_ERR("Matter state update scheduling failed: %" CHIP_ERROR_FORMAT,
				err.Format());
			return -EIO;
		}
		return 0;
	}

	bool HandleScenePulseReset(const struct k_work_delayable *work)
	{
		for (auto *provider : mScenes) {
			if (provider != nullptr && provider->OwnsPulseResetWork(work)) {
				provider->HandlePulseReset();
				return true;
			}
		}
		return false;
	}

private:
	struct Context {
		UpdateRouter *router;
		OutputUpdate update;
	};

	static void ApplyUpdate(intptr_t context)
	{
		auto *pending = reinterpret_cast<Context *>(context);
		pending->router->Dispatch(pending->update);
		chip::Platform::Delete(pending);
	}

	void Dispatch(const OutputUpdate &update)
	{
		if (update.updateReachability) {
			for (auto *provider : mLights) {
				if (provider != nullptr) {
					provider->SetReachable(update.reachable);
				}
			}
			for (auto *provider : mThermostats) {
				if (provider != nullptr) {
					provider->SetReachable(update.reachable);
				}
			}
			for (auto *provider : mScenes) {
				if (provider != nullptr) {
					provider->SetReachable(update.reachable);
				}
			}
		} else if (update.updateScene) {
			if (mScenes[update.sceneIndex] != nullptr) {
				mScenes[update.sceneIndex]->SetState(update.sceneActive);
			}
		} else if (update.updateThermostat &&
			   mThermostats[update.address] != nullptr) {
			mThermostats[update.address]->SetState(
				update.localTemperatureCenti, update.localTemperatureKnown,
				update.heatingSetpointCenti, update.thermostatMode,
				update.heatingKnown, update.heating);
		} else if (mLights[update.address] != nullptr) {
			mLights[update.address]->SetState(update.on, update.updateLevel,
							  update.level);
			if (update.updateColorTemperature) {
				mLights[update.address]->SetColorTemperature(
					update.colorTemperatureMireds);
			}
		}
	}

	PlejdOnOffProvider *(&mLights)[kAddressCount];
	PlejdThermostatProvider *(&mThermostats)[kAddressCount];
	PlejdSceneProvider *(&mScenes)[kSceneCount];
};

} // namespace PlejdMatter

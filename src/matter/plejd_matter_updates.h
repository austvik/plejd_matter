#pragma once

#include <errno.h>
#include <memory>
#include <optional>
#include <stdint.h>
#include <variant>

#include <lib/support/CHIPMem.h>
#include <platform/PlatformManager.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "plejd_light_provider.h"
#include "plejd_motion_provider.h"
#include "plejd_scene_provider.h"
#include "plejd_thermostat_provider.h"

namespace PlejdMatter {

struct LightState {
	bool on;
	uint8_t level;
	bool updateLevel;
};

struct LightUpdate {
	uint8_t address;
	std::optional<LightState> state;
	std::optional<uint16_t> colorTemperatureMireds;
};

struct ThermostatUpdate {
	uint8_t address;
	int16_t localTemperatureCenti;
	bool localTemperatureKnown;
	int16_t heatingSetpointCenti;
	uint8_t thermostatMode;
	bool heatingKnown;
	bool heating;
};

struct SceneUpdate {
	uint8_t sceneIndex;
	bool sceneActive;
};

struct MotionUpdate {
	uint8_t address;
	bool occupied;
};

struct ReachabilityUpdate {
	bool reachable;
};

using Update = std::variant<LightUpdate, ThermostatUpdate, SceneUpdate,
			    MotionUpdate, ReachabilityUpdate>;

class UpdateRouter {
public:
	static constexpr size_t kAddressCount = 256;
	static constexpr size_t kSceneCount = 256;

	UpdateRouter(PlejdOnOffProvider *(&lights)[kAddressCount],
		     PlejdThermostatProvider *(&thermostats)[kAddressCount],
		     PlejdSceneProvider *(&scenes)[kSceneCount],
		     PlejdMotionProvider *(&motions)[kAddressCount])
		: mLights(lights), mThermostats(thermostats), mScenes(scenes),
		  mMotions(motions)
	{
	}

	int ScheduleUpdate(const Update &update)
	{
		std::unique_ptr<Context, ContextDeleter> context(
			chip::Platform::New<Context>(Context{ this, update }));
		if (!context) {
			LOG_ERR("Matter state update allocation failed");
			return -ENOMEM;
		}

		auto *pending = context.release();
		CHIP_ERROR err = chip::DeviceLayer::PlatformMgr().ScheduleWork(
			ApplyUpdate, reinterpret_cast<intptr_t>(pending));
		if (err != CHIP_NO_ERROR) {
			context.reset(pending);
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

	bool HandleMotionClear(const struct k_work_delayable *work)
	{
		for (auto *provider : mMotions) {
			if (provider != nullptr && provider->OwnsClearWork(work)) {
				provider->Clear();
				return true;
			}
		}
		return false;
	}

private:
	struct Context {
		UpdateRouter *router;
		Update update;
	};

	struct ContextDeleter {
		void operator()(Context *context) const { chip::Platform::Delete(context); }
	};

	static void ApplyUpdate(intptr_t context)
	{
		std::unique_ptr<Context, ContextDeleter> pending(
			reinterpret_cast<Context *>(context));
		pending->router->Dispatch(pending->update);
	}

	void Dispatch(const Update &update)
	{
		std::visit([this](const auto &value) { Dispatch(value); }, update);
	}

	void Dispatch(const ReachabilityUpdate &update)
	{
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
		for (auto *provider : mMotions) {
			if (provider != nullptr) {
				provider->SetReachable(update.reachable);
			}
		}
	}

	void Dispatch(const SceneUpdate &update)
	{
		if (mScenes[update.sceneIndex] != nullptr) {
			mScenes[update.sceneIndex]->SetState(update.sceneActive);
		}
	}

	void Dispatch(const MotionUpdate &update)
	{
		if (mMotions[update.address] != nullptr) {
			mMotions[update.address]->SetOccupied(update.occupied);
		}
	}

	void Dispatch(const ThermostatUpdate &update)
	{
		if (mThermostats[update.address] != nullptr) {
			mThermostats[update.address]->SetState(
				update.localTemperatureCenti, update.localTemperatureKnown,
				update.heatingSetpointCenti, update.thermostatMode,
				update.heatingKnown, update.heating);
		}
	}

	void Dispatch(const LightUpdate &update)
	{
		if (mLights[update.address] != nullptr) {
			if (update.state) {
				mLights[update.address]->SetState(
					update.state->on, update.state->updateLevel,
					update.state->level);
			}
			if (update.colorTemperatureMireds) {
				mLights[update.address]->SetColorTemperature(
					*update.colorTemperatureMireds);
			}
		}
	}

	PlejdOnOffProvider *(&mLights)[kAddressCount];
	PlejdThermostatProvider *(&mThermostats)[kAddressCount];
	PlejdSceneProvider *(&mScenes)[kSceneCount];
	PlejdMotionProvider *(&mMotions)[kAddressCount];
};

} // namespace PlejdMatter

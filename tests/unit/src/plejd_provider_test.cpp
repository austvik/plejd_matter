#include <errno.h>
#include <string.h>
#include <sys/types.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/ztest.h>

#include "matter/matter_bridge.h"
#include "matter_fakes.h"
#include "monitor.h"

LOG_MODULE_REGISTER(plejd_provider_test);

static int fake_write_output(uint8_t, bool, bool, uint8_t);
static int fake_write_color(uint8_t, uint16_t);
static int fake_write_setpoint(uint8_t, int16_t);
static int fake_write_mode(uint8_t, uint8_t);
static int fake_activate_scene(uint8_t);
static void fake_update_scene(uint8_t, bool);
static void fake_update_motion(uint8_t, bool);

#define plejd_matter_update_scene fake_update_scene
#define plejd_matter_update_motion fake_update_motion

#include "matter/plejd_light_provider.h"
#include "matter/plejd_scene_provider.h"
#include "matter/plejd_thermostat_provider.h"
#include "matter/plejd_matter_updates.h"
#include "matter/plejd_thermostat_handler.h"

#undef plejd_matter_update_scene
#undef plejd_matter_update_motion

using namespace PlejdMatter;
using Status = chip::Protocols::InteractionModel::Status;

namespace {

class FakeCommands : public PlejdBridge::CommandSink {
public:
	int WriteOutput(uint8_t address, bool on, bool setLevel, uint8_t level) override
	{ return fake_write_output(address, on, setLevel, level); }
	int WriteColorTemperature(uint8_t address, uint16_t mireds) override
	{ return fake_write_color(address, mireds); }
	int WriteThermostatSetpoint(uint8_t address, int16_t setpoint) override
	{ return fake_write_setpoint(address, setpoint); }
	int WriteThermostatMode(uint8_t address, uint8_t mode) override
	{ return fake_write_mode(address, mode); }
	int ActivateScene(uint8_t scene) override { return fake_activate_scene(scene); }
};

FakeCommands testCommands;

struct Notification {
	Nrf::BridgedDeviceDataProvider *provider;
	chip::ClusterId cluster;
	chip::AttributeId attribute;
	uint8_t data[4];
	size_t size;
};

struct Calls {
	int result;
	int writes;
	uint8_t address;
	bool on;
	bool setLevel;
	uint8_t level;
	uint16_t color;
	int16_t setpoint;
	uint8_t mode;
	int sceneUpdates;
	uint8_t sceneIndex;
	bool sceneActive;
	int motionUpdates;
	uint8_t motionAddress;
	bool motionOccupied;
	Notification notifications[16];
	size_t count;
};

Calls calls;
K_SEM_DEFINE(pulse_sem, 0, 1);
k_work *pulse_work;

struct ScheduledWork {
	void (*callback)(intptr_t);
	intptr_t context;
};

ScheduledWork scheduled[8];
size_t scheduled_count;
CHIP_ERROR schedule_result;
bool run_schedule_immediately;
PlejdOnOffProvider *update_lights[UpdateRouter::kAddressCount];
PlejdThermostatProvider *update_thermostats[UpdateRouter::kAddressCount];
PlejdSceneProvider *update_scenes[UpdateRouter::kSceneCount];
PlejdMotionProvider *update_motions[UpdateRouter::kAddressCount];
UpdateRouter update_router(update_lights, update_thermostats, update_scenes,
			   update_motions);

void before(void *)
{
	calls = {};
}

void before_updates(void *)
{
	before(nullptr);
	memset(update_lights, 0, sizeof(update_lights));
	memset(update_thermostats, 0, sizeof(update_thermostats));
	memset(update_scenes, 0, sizeof(update_scenes));
	memset(update_motions, 0, sizeof(update_motions));
	scheduled_count = 0;
	schedule_result = CHIP_NO_ERROR;
	run_schedule_immediately = false;
	matter_fake_reset();
}

void run_scheduled()
{
	zassert_true(scheduled_count > 0);
	const auto work = scheduled[0];
	--scheduled_count;
	memmove(scheduled, scheduled + 1, scheduled_count * sizeof(scheduled[0]));
	work.callback(work.context);
}

void pulse_handler(k_work *) {}

void recording_pulse_handler(k_work *work)
{
	pulse_work = work;
	k_sem_give(&pulse_sem);
}

template <typename T>
CHIP_ERROR write(Nrf::BridgedDeviceDataProvider &provider, chip::ClusterId cluster,
		 chip::AttributeId attribute, T value)
{
	return provider.UpdateState(cluster, attribute, reinterpret_cast<uint8_t *>(&value));
}

template <typename T>
T value_at(size_t index)
{
	T value{};
	zassert_true(index < calls.count);
	zassert_equal(calls.notifications[index].size, sizeof(value));
	memcpy(&value, calls.notifications[index].data, sizeof(value));
	return value;
}

void expect_notification(size_t index, chip::ClusterId cluster, chip::AttributeId attribute)
{
	zassert_true(index < calls.count);
	zassert_equal(calls.notifications[index].cluster, cluster);
	zassert_equal(calls.notifications[index].attribute, attribute);
}

} // namespace

void Nrf::BridgeManager::HandleUpdate(BridgedDeviceDataProvider &provider, chip::ClusterId cluster,
				     chip::AttributeId attribute, void *data, size_t size)
{
	zassert_true(calls.count < ARRAY_SIZE(calls.notifications));
	zassert_true(size <= sizeof(calls.notifications[0].data));
	auto &notification = calls.notifications[calls.count++];
	notification.provider = &provider;
	notification.cluster = cluster;
	notification.attribute = attribute;
	notification.size = size;
	memcpy(notification.data, data, size);
}

CHIP_ERROR chip::DeviceLayer::PlatformManager::ScheduleWork(void (*callback)(intptr_t),
							    intptr_t context)
{
	if (schedule_result != CHIP_NO_ERROR) {
		return schedule_result;
	}
	if (run_schedule_immediately) {
		callback(context);
		return CHIP_NO_ERROR;
	}
	zassert_true(scheduled_count < ARRAY_SIZE(scheduled));
	scheduled[scheduled_count++] = { callback, context };
	return CHIP_NO_ERROR;
}

chip::DeviceLayer::PlatformManager &chip::DeviceLayer::PlatformMgr()
{
	static PlatformManager manager;
	return manager;
}

static int fake_write_output(uint8_t address, bool on, bool setLevel, uint8_t level)
{
	++calls.writes;
	calls.address = address;
	calls.on = on;
	calls.setLevel = setLevel;
	calls.level = level;
	return calls.result;
}

static int fake_write_color(uint8_t address, uint16_t color)
{
	++calls.writes;
	calls.address = address;
	calls.color = color;
	return calls.result;
}

static int fake_write_setpoint(uint8_t address, int16_t setpoint)
{
	++calls.writes;
	calls.address = address;
	calls.setpoint = setpoint;
	return calls.result;
}

static int fake_write_mode(uint8_t address, uint8_t mode)
{
	++calls.writes;
	calls.address = address;
	calls.mode = mode;
	return calls.result;
}

static int fake_activate_scene(uint8_t scene)
{
	++calls.writes;
	calls.sceneIndex = scene;
	return calls.result;
}

static void fake_update_scene(uint8_t scene, bool active)
{
	++calls.sceneUpdates;
	calls.sceneIndex = scene;
	calls.sceneActive = active;
}

static void fake_update_motion(uint8_t address, bool occupied)
{
	++calls.motionUpdates;
	calls.motionAddress = address;
	calls.motionOccupied = occupied;
}

ZTEST_SUITE(plejd_provider, NULL, NULL, before, NULL, NULL);

ZTEST(plejd_provider, test_each_provider_uses_its_injected_command_sink)
{
	struct RecordingCommands : FakeCommands {
		int writes{};
		int WriteOutput(uint8_t, bool, bool, uint8_t) override
		{
			++writes;
			return 0;
		}
	};
	RecordingCommands first;
	RecordingCommands second;
	PlejdOnOffProvider lightA(first, 11, false, false);
	PlejdOnOffProvider lightB(second, 12, false, false);
	zassert_true(write(lightA, OnOff::Id, OnOff::Attributes::OnOff::Id, uint8_t{1}) == CHIP_NO_ERROR);
	zassert_equal(first.writes, 1);
	zassert_equal(second.writes, 0);
	zassert_true(write(lightB, OnOff::Id, OnOff::Attributes::OnOff::Id, uint8_t{1}) == CHIP_NO_ERROR);
	zassert_equal(first.writes, 1);
	zassert_equal(second.writes, 1);
}

ZTEST(plejd_provider, test_monitor_errors_map_to_matter_errors)
{
	zassert_true(MapMonitorError(0) == CHIP_NO_ERROR);
	zassert_true(MapMonitorError(-ENOTCONN) == CHIP_ERROR_INCORRECT_STATE);
	zassert_true(MapMonitorError(-ENOTSUP) == CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE);
	zassert_true(MapMonitorError(-ENOENT) == CHIP_ERROR_NOT_FOUND);
	zassert_true(MapMonitorError(-ENOBUFS) == CHIP_ERROR_NO_MEMORY);
	zassert_true(MapMonitorError(-EINVAL) == CHIP_ERROR_INVALID_ARGUMENT);
	zassert_true(MapMonitorError(-EIO) == CHIP_ERROR_INTERNAL);
}

ZTEST(plejd_provider, test_light_writes_forward_and_preserve_on_state_on_error)
{
	PlejdOnOffProvider light(testCommands, 11, true, true);
	zassert_true(light.UpdateState(OnOff::Id, OnOff::Attributes::OnOff::Id, nullptr) ==
		     CHIP_ERROR_INVALID_ARGUMENT);
	zassert_true(write(light, OnOff::Id, OnOff::Attributes::OnOff::Id, uint8_t{1}) ==
		     CHIP_NO_ERROR);
	zassert_equal(calls.address, 11);
	zassert_true(calls.on);
	zassert_false(calls.setLevel);
	calls.result = -ENOTCONN;
	zassert_true(write(light, OnOff::Id, OnOff::Attributes::OnOff::Id, uint8_t{0}) ==
		     CHIP_ERROR_INCORRECT_STATE);
	calls.result = 0;
	zassert_true(write(light, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id,
			   uint8_t{254}) == CHIP_NO_ERROR);
	zassert_true(calls.on);
	zassert_true(calls.setLevel);
	zassert_equal(calls.level, 255);
	zassert_true(write(light, ColorControl::Id,
			   ColorControl::Attributes::ColorTemperatureMireds::Id,
			   uint16_t{350}) == CHIP_NO_ERROR);
	zassert_equal(calls.color, 350);
}

ZTEST(plejd_provider, test_light_level_scales_to_plejd_range)
{
	PlejdOnOffProvider light(testCommands, 11, true, false);
	const uint8_t matterLevels[] = { 0, 127, 254 };
	const uint8_t plejdLevels[] = { 0, 127, 255 };

	for (size_t i = 0; i < ARRAY_SIZE(matterLevels); ++i) {
		zassert_true(write(light, LevelControl::Id,
				   LevelControl::Attributes::CurrentLevel::Id,
				   matterLevels[i]) == CHIP_NO_ERROR);
		zassert_true(calls.setLevel);
		zassert_equal(calls.level, plejdLevels[i]);
	}
}

ZTEST(plejd_provider, test_light_capabilities_and_notifications)
{
	PlejdOnOffProvider light(testCommands, 11, false, false);
	zassert_true(write(light, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id,
			   uint8_t{100}) == CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE);
	zassert_true(write(light, ColorControl::Id,
			   ColorControl::Attributes::ColorTemperatureMireds::Id,
			   uint16_t{300}) == CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE);
	light.SetColorTemperature(300);
	light.SetState(true, true, 100);
	light.SetState(true, true, 100);
	light.SetReachable(false);
	light.SetReachable(false);
	zassert_equal(calls.count, 2);
	expect_notification(0, OnOff::Id, OnOff::Attributes::OnOff::Id);
	zassert_true(value_at<bool>(0));
	expect_notification(1, BridgedDeviceBasicInformation::Id,
			    BridgedDeviceBasicInformation::Attributes::Reachable::Id);
	zassert_false(value_at<bool>(1));

	PlejdOnOffProvider dimmer(testCommands, 12, true, true);
	dimmer.SetState(true, true, 100);
	dimmer.SetColorTemperature(320);
	zassert_equal(calls.count, 5);
	expect_notification(3, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id);
	zassert_equal(value_at<uint8_t>(3), 100);
	expect_notification(4, ColorControl::Id,
			    ColorControl::Attributes::ColorTemperatureMireds::Id);
	zassert_equal(value_at<uint16_t>(4), 320);
}

ZTEST(plejd_provider, test_scene_activation_failure_and_pulse)
{
	PlejdSceneProvider scene(testCommands, 7, pulse_handler);
	zassert_true(scene.UpdateState(OnOff::Id, OnOff::Attributes::OnOff::Id, nullptr) ==
		     CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE);
	calls.result = -ENOENT;
	zassert_true(write(scene, OnOff::Id, OnOff::Attributes::OnOff::Id, uint8_t{1}) ==
		     CHIP_ERROR_NOT_FOUND);
	zassert_equal(calls.count, 0);
	calls.result = 0;
	zassert_true(write(scene, OnOff::Id, OnOff::Attributes::OnOff::Id, uint8_t{1}) ==
		     CHIP_NO_ERROR);
	zassert_equal(calls.sceneIndex, 7);
	zassert_equal(calls.count, 1);
	zassert_true(value_at<bool>(0));
	scene.HandlePulseReset();
	zassert_equal(calls.sceneUpdates, 1);
	zassert_equal(calls.sceneIndex, 7);
	zassert_false(calls.sceneActive);
	zassert_true(write(scene, OnOff::Id, OnOff::Attributes::OnOff::Id, uint8_t{0}) ==
		     CHIP_NO_ERROR);
	zassert_equal(calls.count, 2);
	zassert_false(value_at<bool>(1));
	scene.SetReachable(false);
	scene.SetReachable(false);
	zassert_equal(calls.count, 3);
}

ZTEST(plejd_provider, test_scene_pulse_is_scheduled_and_cancelled)
{
	PlejdSceneProvider scene(testCommands, 7, recording_pulse_handler);
	k_sem_reset(&pulse_sem);
	pulse_work = nullptr;
	scene.SetState(true);
	zassert_equal(k_sem_take(&pulse_sem, K_MSEC(1500)), 0);
	zassert_not_null(pulse_work);
	zassert_true(scene.OwnsPulseResetWork(k_work_delayable_from_work(pulse_work)));
	k_work_sync sync{};
	(void)k_work_flush_delayable(k_work_delayable_from_work(pulse_work), &sync);

	scene.SetState(true);
	scene.SetState(false);
	zassert_equal(k_sem_take(&pulse_sem, K_MSEC(1200)), -EAGAIN);
}

ZTEST(plejd_provider, test_thermostat_writes_validate_and_forward)
{
	PlejdThermostatProvider thermostat(testCommands, 36, 1500, 2700);
	zassert_true(thermostat.UpdateState(Thermostat::Id,
		     Thermostat::Attributes::SystemMode::Id, nullptr) == CHIP_ERROR_INVALID_ARGUMENT);
	zassert_true(write(thermostat, Thermostat::Id,
			   Thermostat::Attributes::OccupiedHeatingSetpoint::Id,
			   int16_t{1499}) == CHIP_ERROR_INVALID_ARGUMENT);
	zassert_equal(calls.writes, 0);
	calls.result = -ENOTCONN;
	zassert_true(write(thermostat, Thermostat::Id,
			   Thermostat::Attributes::OccupiedHeatingSetpoint::Id,
			   int16_t{2100}) == CHIP_ERROR_INCORRECT_STATE);
	zassert_equal(calls.count, 0);
	calls.result = 0;
	zassert_true(write(thermostat, Thermostat::Id,
			   Thermostat::Attributes::OccupiedHeatingSetpoint::Id,
			   int16_t{2100}) == CHIP_NO_ERROR);
	zassert_equal(calls.address, 36);
	zassert_equal(calls.setpoint, 2100);
	zassert_equal(value_at<int16_t>(0), 2100);
	zassert_true(write(thermostat, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
			   uint8_t{3}) == CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE);
	calls.result = -ENOTCONN;
	zassert_true(write(thermostat, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
			   uint8_t{0}) == CHIP_ERROR_INCORRECT_STATE);
	zassert_equal(calls.count, 1);
	calls.result = 0;
	zassert_true(write(thermostat, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
			   uint8_t{0}) == CHIP_NO_ERROR);
	zassert_equal(calls.mode, 0);
	zassert_equal(value_at<uint8_t>(1), 0);
}

ZTEST(plejd_provider, test_thermostat_state_and_adjustment)
{
	PlejdThermostatProvider thermostat(testCommands, 36, 1500, 2700);
	thermostat.SetState(2150, true, 2300, 0, true, true);
	zassert_equal(calls.count, 5);
	expect_notification(0, Thermostat::Id, Thermostat::Attributes::LocalTemperature::Id);
	zassert_equal(value_at<int16_t>(0), 2150);
	expect_notification(1, TemperatureMeasurement::Id,
			    TemperatureMeasurement::Attributes::MeasuredValue::Id);
	expect_notification(4, Thermostat::Id, Thermostat::Attributes::ThermostatRunningState::Id);
	thermostat.SetState(2150, true, 2300, 0, false, false);
	zassert_equal(calls.count, 5);
	thermostat.SetState(0, false, 2300, 0, true, false);
	zassert_equal(value_at<int16_t>(5), INT16_MIN);
	zassert_equal(calls.count, 8);
	zassert_true(thermostat.AdjustSetpoint(127) == Status::Success);
	zassert_equal(calls.setpoint, 2700);
	calls.result = -EIO;
	zassert_true(thermostat.AdjustSetpoint(-10) == Status::Failure);
	zassert_equal(calls.setpoint, 2600);
	thermostat.SetReachable(false);
	thermostat.SetReachable(false);
	expect_notification(calls.count - 1, BridgedDeviceBasicInformation::Id,
			    BridgedDeviceBasicInformation::Attributes::Reachable::Id);
}

ZTEST(plejd_provider, test_thermostat_mode_conversion)
{
	PlejdThermostatProvider thermostat(testCommands, 36, 1500, 2700);
	zassert_true(write(thermostat, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
			   uint8_t{0}) == CHIP_NO_ERROR);
	zassert_equal(calls.mode, 0);
	zassert_equal(value_at<uint8_t>(0), 0);
	zassert_true(write(thermostat, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
			   uint8_t{4}) == CHIP_NO_ERROR);
	zassert_equal(calls.mode, 7);
	zassert_equal(value_at<uint8_t>(1), 4);
	int writes = calls.writes;
	zassert_true(write(thermostat, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
			   uint8_t{1}) == CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE);
	zassert_true(write(thermostat, Thermostat::Id, Thermostat::Attributes::SystemMode::Id,
			   uint8_t{3}) == CHIP_ERROR_UNSUPPORTED_CHIP_FEATURE);
	zassert_equal(calls.writes, writes);
	thermostat.SetState(0, false, 2000, 0, false, false);
	zassert_equal(value_at<uint8_t>(2), 0);
	thermostat.SetState(0, false, 2000, 7, false, false);
	zassert_equal(value_at<uint8_t>(3), 4);
	thermostat.SetState(0, false, 2000, 0, false, false);
	thermostat.SetState(0, false, 2000, 1, false, false);
	zassert_equal(value_at<uint8_t>(5), 4);
}

ZTEST_SUITE(plejd_thermostat_handler, NULL, NULL, before, NULL, NULL);

ZTEST(plejd_thermostat_handler, test_registration_targets_endpoint_and_propagates_error)
{
	PlejdThermostatProvider provider(testCommands, 36, 1500, 2700);
	PlejdThermostatCommandHandler handler(12, &provider);
	auto &registry = chip::app::CommandHandlerInterfaceRegistry::Instance();
	registry.result = CHIP_ERROR_INCORRECT_STATE;
	zassert_true(handler.Init() == CHIP_ERROR_INCORRECT_STATE);
	zassert_equal(registry.lastHandler, &handler);
	zassert_true(handler.Matches(12, Thermostat::Id));
	zassert_false(handler.Matches(13, Thermostat::Id));
	registry.result = CHIP_NO_ERROR;
	zassert_true(handler.Init() == CHIP_NO_ERROR);
}

ZTEST(plejd_thermostat_handler, test_heat_adjustment_is_forwarded_and_clamped)
{
	PlejdThermostatProvider provider(testCommands, 36, 1500, 2700);
	PlejdThermostatCommandHandler handler(12, &provider);
	Thermostat::Commands::SetpointRaiseLower::DecodableType request{};
	request.mode = Thermostat::SetpointRaiseLowerModeEnum::kHeat;
	request.amount = 127;
	chip::app::ConcreteCommandPath path{ 12, Thermostat::Id,
		Thermostat::Commands::SetpointRaiseLower::Id };
	chip::app::CommandHandler result;
	chip::app::CommandHandlerInterface::HandlerContext ctx{ result, path, &request };
	handler.InvokeCommand(ctx);
	zassert_true(ctx.mCommandHandled);
	zassert_equal(result.statusCount, 1);
	zassert_true(result.status == Status::Success);
	zassert_equal(result.responsePath.mEndpointId, 12);
	zassert_equal(calls.writes, 1);
	zassert_equal(calls.address, 36);
	zassert_equal(calls.setpoint, 2700);
}

ZTEST(plejd_thermostat_handler, test_unsupported_modes_and_failed_write)
{
	PlejdThermostatProvider provider(testCommands, 36, 1500, 2700);
	PlejdThermostatCommandHandler handler(12, &provider);
	Thermostat::Commands::SetpointRaiseLower::DecodableType request{};
	chip::app::ConcreteCommandPath path{ 12, Thermostat::Id,
		Thermostat::Commands::SetpointRaiseLower::Id };
	request.mode = Thermostat::SetpointRaiseLowerModeEnum::kCool;
	request.amount = 5;
	chip::app::CommandHandler cool;
	chip::app::CommandHandlerInterface::HandlerContext coolCtx{ cool, path, &request };
	handler.InvokeCommand(coolCtx);
	zassert_true(cool.status == Status::UnsupportedCommand);
	zassert_equal(calls.writes, 0);

	request.mode = Thermostat::SetpointRaiseLowerModeEnum::kBoth;
	chip::app::CommandHandler both;
	chip::app::CommandHandlerInterface::HandlerContext bothCtx{ both, path, &request };
	handler.InvokeCommand(bothCtx);
	zassert_true(both.status == Status::UnsupportedCommand);
	zassert_equal(calls.writes, 0);

	request.mode = Thermostat::SetpointRaiseLowerModeEnum::kHeat;
	calls.result = -ENOTCONN;
	chip::app::CommandHandler failure;
	chip::app::CommandHandlerInterface::HandlerContext failureCtx{ failure, path, &request };
	handler.InvokeCommand(failureCtx);
	zassert_equal(failure.statusCount, 1);
	zassert_true(failure.status == Status::Failure);
	zassert_equal(calls.writes, 1);
	zassert_equal(calls.setpoint, 2050);
}

ZTEST(plejd_thermostat_handler, test_unrelated_command_is_not_handled)
{
	PlejdThermostatProvider provider(testCommands, 36, 1500, 2700);
	PlejdThermostatCommandHandler handler(12, &provider);
	Thermostat::Commands::SetpointRaiseLower::DecodableType request{};
	chip::app::ConcreteCommandPath path{ 12, Thermostat::Id, 99 };
	chip::app::CommandHandler result;
	chip::app::CommandHandlerInterface::HandlerContext ctx{ result, path, &request };
	handler.InvokeCommand(ctx);
	zassert_false(ctx.mCommandHandled);
	zassert_equal(result.statusCount, 0);
	zassert_equal(calls.writes, 0);
}

ZTEST_SUITE(plejd_matter_updates, NULL, NULL, before_updates, NULL, NULL);

ZTEST(plejd_matter_updates, test_light_updates_are_copied_and_dispatched_in_order)
{
	PlejdOnOffProvider light(testCommands, 255, true, true);
	update_lights[255] = &light;
	LightUpdate update{ 255, LightState{ true, 100, true }, 320 };
	zassert_equal(update_router.ScheduleUpdate(update), 0);
	update.state = LightState{ false, 40, true };
	update.colorTemperatureMireds.reset();
	zassert_equal(update_router.ScheduleUpdate(update), 0);
	zassert_equal(calls.count, 0);
	zassert_equal(matter_fake_live_allocations(), 2);

	run_scheduled();
	zassert_equal(calls.count, 3);
	zassert_equal(calls.notifications[0].provider, &light);
	zassert_true(value_at<bool>(0));
	zassert_equal(value_at<uint8_t>(1), 100);
	zassert_equal(value_at<uint16_t>(2), 320);
	run_scheduled();
	zassert_equal(calls.count, 5);
	zassert_false(value_at<bool>(3));
	zassert_equal(value_at<uint8_t>(4), 40);
	zassert_equal(matter_fake_live_allocations(), 0);
}

ZTEST(plejd_matter_updates, test_reachability_broadcast)
{
	PlejdOnOffProvider light(testCommands, 1, false, false);
	PlejdOnOffProvider other(testCommands, 255, false, false);
	PlejdThermostatProvider thermostat(testCommands, 2, 1500, 2700);
	PlejdSceneProvider scene(testCommands, 255, pulse_handler);
	PlejdMotionProvider motion(46, pulse_handler);
	update_lights[1] = &light;
	update_lights[255] = &other;
	update_thermostats[2] = &thermostat;
	update_scenes[255] = &scene;
	update_motions[46] = &motion;
	zassert_equal(update_router.ScheduleUpdate(ReachabilityUpdate{ false }), 0);
	run_scheduled();
	zassert_equal(calls.count, 5);
	zassert_equal(calls.notifications[0].provider, &light);
	zassert_equal(calls.notifications[1].provider, &other);
	zassert_equal(calls.notifications[2].provider, &thermostat);
	zassert_equal(calls.notifications[3].provider, &scene);
	zassert_equal(calls.notifications[4].provider, &motion);
	for (size_t i = 0; i < calls.count; ++i) {
		expect_notification(i, BridgedDeviceBasicInformation::Id,
				    BridgedDeviceBasicInformation::Attributes::Reachable::Id);
		zassert_false(value_at<bool>(i));
	}
	zassert_equal(matter_fake_live_allocations(), 0);
}

ZTEST(plejd_matter_updates, test_color_update_does_not_change_light_state)
{
	PlejdOnOffProvider light(testCommands, 29, true, true);
	update_lights[29] = &light;
	zassert_equal(update_router.ScheduleUpdate(
		LightUpdate{ 29, LightState{ true, 0, false }, std::nullopt }), 0);
	run_scheduled();
	zassert_equal(calls.count, 1);
	zassert_true(value_at<bool>(0));

	zassert_equal(update_router.ScheduleUpdate(
		LightUpdate{ 29, std::nullopt, 320 }), 0);
	run_scheduled();
	zassert_equal(calls.count, 2);
	expect_notification(1, ColorControl::Id,
			    ColorControl::Attributes::ColorTemperatureMireds::Id);
	zassert_equal(value_at<uint16_t>(1), 320);
}

ZTEST(plejd_matter_updates, test_motion_updates_and_clear)
{
	PlejdMotionProvider motion(46, pulse_handler);
	update_motions[46] = &motion;

	motion.SetOccupied(true);
	zassert_equal(calls.count, 1);
	expect_notification(0, OccupancySensing::Id,
			    OccupancySensing::Attributes::Occupancy::Id);
	zassert_equal(value_at<uint8_t>(0), 1U);
	motion.SetOccupied(true);
	zassert_equal(calls.count, 1);
	motion.Clear();
	zassert_equal(calls.motionUpdates, 1);
	zassert_equal(calls.motionAddress, 46U);
	zassert_false(calls.motionOccupied);
	motion.SetOccupied(false);
	zassert_equal(calls.count, 2);
	zassert_equal(value_at<uint8_t>(1), 0U);

	MotionUpdate update{ 46, true };
	zassert_equal(update_router.ScheduleUpdate(update), 0);
	run_scheduled();
	zassert_equal(calls.count, 3);
	zassert_equal(calls.notifications[2].provider, &motion);
	zassert_equal(value_at<uint8_t>(2), 1U);
	motion.SetOccupied(false);
}

ZTEST(plejd_matter_updates, test_thermostat_and_scene_dispatch_and_missing_entries)
{
	PlejdThermostatProvider thermostat(testCommands, 36, 1500, 2700);
	PlejdSceneProvider scene(testCommands, 7, pulse_handler);
	update_thermostats[36] = &thermostat;
	update_scenes[7] = &scene;
	ThermostatUpdate thermostatUpdate{ 36, 2150, true, 2300, 0, true, true };
	zassert_equal(update_router.ScheduleUpdate(thermostatUpdate), 0);
	run_scheduled();
	zassert_equal(calls.count, 5);
	zassert_equal(calls.notifications[0].provider, &thermostat);
	zassert_equal(value_at<int16_t>(0), 2150);
	zassert_equal(value_at<int16_t>(2), 2300);

	SceneUpdate update{ 7, true };
	zassert_equal(update_router.ScheduleUpdate(update), 0);
	run_scheduled();
	zassert_equal(calls.count, 6);
	zassert_equal(calls.notifications[5].provider, &scene);
	zassert_true(value_at<bool>(5));
	update.sceneActive = false;
	zassert_equal(update_router.ScheduleUpdate(update), 0);
	run_scheduled();
	zassert_equal(calls.count, 7);
	zassert_false(value_at<bool>(6));

	update.sceneIndex = 8;
	zassert_equal(update_router.ScheduleUpdate(update), 0);
	run_scheduled();
	thermostatUpdate.address = 37;
	zassert_equal(update_router.ScheduleUpdate(thermostatUpdate), 0);
	run_scheduled();
	zassert_equal(calls.count, 7);
	zassert_equal(matter_fake_live_allocations(), 0);
}

ZTEST(plejd_matter_updates, test_scene_pulse_is_routed_to_owner)
{
	PlejdSceneProvider scene(testCommands, 7, recording_pulse_handler);
	update_scenes[7] = &scene;
	k_work_delayable unrelated{};
	zassert_false(update_router.HandleScenePulseReset(&unrelated));
	k_sem_reset(&pulse_sem);
	pulse_work = nullptr;
	scene.SetState(true);
	zassert_equal(k_sem_take(&pulse_sem, K_MSEC(1500)), 0);
	zassert_not_null(pulse_work);
	auto *work = k_work_delayable_from_work(pulse_work);
	k_work_sync sync{};
	(void)k_work_flush_delayable(work, &sync);
	zassert_true(update_router.HandleScenePulseReset(work));
	zassert_equal(calls.sceneUpdates, 1);
	zassert_equal(calls.sceneIndex, 7);
	zassert_false(calls.sceneActive);
	scene.SetState(false);
}

ZTEST(plejd_matter_updates, test_allocation_and_scheduling_failures_release_memory)
{
	LightUpdate update{};
	matter_fake_fail_alloc(true);
	zassert_equal(update_router.ScheduleUpdate(update), -ENOMEM);
	zassert_equal(scheduled_count, 0);
	zassert_equal(matter_fake_live_allocations(), 0);
	matter_fake_fail_alloc(false);
	schedule_result = CHIP_ERROR_INTERNAL;
	zassert_equal(update_router.ScheduleUpdate(update), -EIO);
	zassert_equal(scheduled_count, 0);
	zassert_equal(matter_fake_live_allocations(), 0);
}

ZTEST(plejd_matter_updates, test_callback_can_complete_before_schedule_returns)
{
	run_schedule_immediately = true;
	zassert_equal(update_router.ScheduleUpdate(ReachabilityUpdate{ false }), 0);
	zassert_equal(scheduled_count, 0);
	zassert_equal(matter_fake_live_allocations(), 0);
}

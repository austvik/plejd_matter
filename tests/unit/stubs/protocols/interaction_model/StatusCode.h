#pragma once

#include <stdint.h>

namespace chip::Protocols::InteractionModel {
enum class Status : uint8_t {
#define CHIP_IM_STATUS_CODE(name, spec_name, value) name = value,
#include <protocols/interaction_model/StatusCodeList.h>
#undef CHIP_IM_STATUS_CODE
};
}

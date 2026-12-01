/* Shared fakes and helpers for the Matter device class tests. */
#pragma once

#include <errno.h>
#include <string.h>
#include <sys/types.h>

#include <zephyr/ztest.h>

#include "matter/plejd_matter_endpoints.h"

void matter_fake_reset(void);
void matter_fake_fail_alloc(bool fail);
int matter_fake_live_allocations(void);

template <typename T, typename D>
static inline CHIP_ERROR ReadAttr(D &dev, chip::ClusterId cluster, chip::AttributeId attr, T &out)
{
	uint8_t buf[16] = {};
	CHIP_ERROR err = dev.HandleRead(cluster, attr, buf, sizeof(buf));
	if (err == CHIP_NO_ERROR) {
		memcpy(&out, buf, sizeof(T));
	}
	return err;
}

template <typename T, typename D>
static inline CHIP_ERROR WriteAttr(D &dev, chip::ClusterId cluster, chip::AttributeId attr, T value)
{
	return dev.HandleWrite(cluster, attr, reinterpret_cast<uint8_t *>(&value), sizeof(T));
}

template <typename T, typename D>
static inline CHIP_ERROR ChangeAttr(D &dev, chip::ClusterId cluster, chip::AttributeId attr, T value)
{
	return dev.HandleAttributeChange(cluster, attr, &value, sizeof(T));
}

#define ASSERT_OK(expr) zassert_true((expr) == CHIP_NO_ERROR, #expr " failed")
#define ASSERT_ERR(expected, expr) zassert_true((expr) == (expected), #expr " wrong error")

/* SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors */
#ifndef NES_SNAPSHOT_H
#define NES_SNAPSHOT_H

#include "machine_state.h"

uint32_t nes_snapshot_build_id(void);
void nes_snapshot(struct state_stream *state);

#endif

/*
 *  TCC IR - Fold a `base + #imm` address into a displacement load/store (pre-SSA engine)
 *
 *  Copyright (c) 2025 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

#pragma once

#include "opt_engine.h"

int tcc_ir_opt_gens_disp_ex(struct IROptCtx *ctx);


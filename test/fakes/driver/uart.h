// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT

#pragma once
#include <cstddef>

#define UART_NUM_0 0
int uart_get_tx_buffer_free_size(int port, size_t* size);

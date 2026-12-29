// SPDX-License-Identifier: MIT
#define RIFT_NATIVE12
#include "transport.hpp"
#include "reference.hpp"
#include "acoustic_stream.hpp"
// Native API compile check. DXR execution requires a compatible adapter.
static_assert(sizeof(rift::Transport::Params)==464);

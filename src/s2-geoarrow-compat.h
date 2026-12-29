#pragma once

// Load the package-owned definitions before s2geography's standalone ABI header.
// Current geoarrow-c supplies these types without the GEOARROW_C_ABI guard that
// s2geography uses to decide whether it must declare them itself.
#include "geoarrow/geoarrow.h"

#ifndef GEOARROW_C_ABI
#define GEOARROW_C_ABI
#endif

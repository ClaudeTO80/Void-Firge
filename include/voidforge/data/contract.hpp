#pragma once

// Preferred product-branded include path. The stable data model remains in
// simp::data because SIMP is the optimization method represented by this API.
#include <simp/data/contract.hpp>

namespace voidforge {
namespace data = ::simp::data;
}

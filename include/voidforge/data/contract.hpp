/// @file contract.hpp
/// @brief Product-branded entry point for the data contract.
#pragma once

// Preferred product-branded include path. The stable data model remains in
// simp::data because SIMP is the optimization method the API represents.
#include <simp/data/contract.hpp>

namespace voidforge {
/// Alias of simp::data, kept under the product namespace.
namespace data = ::simp::data;
}

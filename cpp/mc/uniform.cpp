#include "uniform.h"

#include <limits>

namespace deep_pricer::mc {

double uniform_open01(std::uint32_t x) { 
	return (static_cast<double>(x) + 0.5) * 0x1p-32;
}

}  // namespace deep_pricer::mc

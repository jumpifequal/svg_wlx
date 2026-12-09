#pragma once

#include <vector>

// Read plain SVG markup or expand a gzip-compressed SVGZ in memory.
std::vector<BYTE> read_svg_source(PCWSTR path, DWORD size_limit = MAXDWORD - 1);

#pragma once

#include <stddef.h>
#include <vector>

bool parameterspeichern(
    int anzahl,
    int modus,
    const std::vector<std::vector<float>>& in_out,
    const std::vector<std::vector<float>>& in_in,
    char* outFilename = nullptr,
    size_t outFilenameSize = 0);

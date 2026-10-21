#pragma once

#include <cstddef>
#include <functional>

namespace pdfkram
{

/// How far a long task got: `done` of `total` steps of its current stage
struct Progress
{
    enum class Stage
    {
        Compressing, ///< Steps are images
        Writing,     ///< Steps are percent
    };

    Stage       stage = Stage::Writing;
    std::size_t done  = 0;
    std::size_t total = 0;
};

/// Told about progress on the thread doing the work; may be empty
using ProgressHandler = std::function<void(const Progress&)>;

} // namespace pdfkram

#pragma once

#include <windows.h>
#include <string_view>

namespace bf3::runtime {
enum class PromptStyle { Xbox360, PS3 };
struct PromptConfig {
    PromptStyle style = PromptStyle::Xbox360;
    bool valid = true;
};
struct UiScalingConfig {
    bool enabled = true;
    bool valid = true;
};

PromptConfig parse_prompt_style(std::wstring_view value) noexcept;
PromptConfig read_prompt_config(const wchar_t* path) noexcept;
UiScalingConfig parse_ui_scaling_fix(std::wstring_view value) noexcept;
UiScalingConfig read_ui_scaling_config(const wchar_t* path) noexcept;
} // namespace bf3::runtime

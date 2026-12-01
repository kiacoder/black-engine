"""Preserve first-match semantics without MSVC's deeply nested else-if limit."""
from pathlib import Path
p=Path(__file__).resolve().parents[1]/"engine/rhi/rhi_vulkan.cpp"
s=p.read_text()
a=s.index("        const std::uint32_t* spirv = nullptr;")
b=s.index("        VkShaderModuleCreateInfo info",a)
part=s[a:b]
needle="} else if (stage =="
count=part.count(needle)
assert count>90,count
part=part.replace(needle,"}\n        if (!spirv && stage ==")
last='} else {\n            lastError_ = "CreateShader: source/stage is not in the build-time-compiled Vulkan shader set";'
assert part.count(last)==1
part=part.replace(last,'}\n        if (!spirv) {\n            lastError_ = "CreateShader: source/stage is not in the build-time-compiled Vulkan shader set";')
p.write_text(s[:a]+part+s[b:],encoding="utf-8",newline="\n")
print("Flattened",count,"exact source matches")

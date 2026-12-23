# The framegen library inside Gamescope's build; CMakeLists.txt builds the same sources on their own.
# dxbc-spirv (MIT) translates the Direct3D shaders of a Lossless.dll without SPIR-V ones.
dxbc_spirv_proj = subproject('dxbc-spirv', default_options: ['enable_sm3=false', 'default_library=static'])

framegen_lib = static_library(
  'framegen',
  [
    'src/ComputeImage.cpp',
    'src/Device.cpp',
    'src/DxbcTranslation.cpp',
    'src/FramePacer.cpp',
    'src/LosslessGenerator.cpp',
    'src/LosslessImages.cpp',
    'src/LosslessPipelines.cpp',
    'src/LosslessShaders.cpp',
    'src/PeResources.cpp',
    'src/SpirvInterface.cpp',
  ],
  include_directories: include_directories('include', 'src', '../thirdparty/SPIRV-Headers/include/spirv/unified1'),
  dependencies: [ dxbc_spirv_proj.get_variable('dxbc_spv_dep'), vulkan_dep.partial_dependency(compile_args: true, includes: true) ],
)

framegen_dep = declare_dependency(
  link_with: framegen_lib,
  include_directories: include_directories('include'),
)

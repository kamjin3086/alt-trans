# Release-only x64 triplet for the Windows installer.
#
# vcpkg's default x64-windows triplet installs both Release and Debug libraries.
# With a multi-config Visual Studio generator, CMake can resolve the Debug copy of
# an import library discovered by find_library(), which mixes debug objects into
# the Release link and fails with LNK2038 (MDd_DynamicDebug vs MD_DynamicRelease).
# Building Release only removes that ambiguity and halves the vcpkg build time.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE dynamic)
set(VCPKG_BUILD_TYPE release)

cmake_minimum_required(VERSION 3.23)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

project(libdmg CXX)

option(BUILD_SHARED_LIBS "Build libdmg as a shared library" ON)

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH}
	"${CMAKE_CURRENT_SOURCE_DIR}/cmake_modules/")

include(ClangFormat)
include(ClangTidy)
include(FindLibXml2)
include(LTO)
include(FetchContent)

find_package(LibXml2 REQUIRED)

set(BUILD_GMOCK OFF CACHE INTERNAL "")
set(BUILD_TESTING OFF CACHE INTERNAL "")
set(INSTALL_GTEST OFF CACHE INTERNAL "")
set(INSTALL_UTILS OFF CACHE INTERNAL "")
set(WITH_ALL_FALLBACKS OFF CACHE INTERNAL "")
set(WITH_CODE_COVERAGE OFF CACHE INTERNAL "")
set(WITH_NATIVE_INSTRUCTIONS ON CACHE INTERNAL "")
set(WITH_OPTIM ON CACHE INTERNAL "")
set(ZLIB_COMPAT OFF CACHE INTERNAL "")
set(WITH_SANITIZER "None" CACHE INTERNAL "")
set(ZLIB_ALIASES ON CACHE INTERNAL "")
set(WITH_RUNTIME_CPU_DETECTION ON CACHE INTERNAL "")
set(WITH_REDUCED_MEM OFF CACHE INTERNAL "")
set(WITH_NEW_STRATEGIES ON CACHE INTERNAL "")
set(WITH_MAINTAINER_WARNINGS OFF CACHE INTERNAL "")
set(WITH_GZFILEOP OFF CACHE INTERNAL "")

FetchContent_Declare(
	zlib-ng
	GIT_REPOSITORY https://github.com/zlib-ng/zlib-ng.git
	GIT_TAG 2.3.3
	EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(zlib-ng)

if(NOT TARGET ZLIB::ZLIB AND TARGET zlib-ng)
	add_library(ZLIB::ZLIB ALIAS zlib-ng)
endif()

find_package(BZip2 REQUIRED)

find_package(Iconv REQUIRED)

set(
	SOURCES
	"unichar.cpp"
	"Reader.cpp"
	"FileReader.cpp"
	"HFSVolume.cpp"
	"AppleDisk.cpp"
	"SubReader.cpp"
	"HFSBTree.cpp"
	"HFSFork.cpp"
	"HFSCatalogBTree.cpp"
	"HFSExtentsOverflowBTree.cpp"
	"HFSAttributeBTree.cpp"

	"DMGExtractor.cpp"
	"DMGDisk.cpp"
	"DMGPartition.cpp"
	"DMGDecompressor.cpp"
	"adc.cpp"
	"HFSZlibReader.cpp"
	"MemoryReader.cpp"

	"GPTDisk.cpp"

	"MacBinary.cpp"
	"ResourceFork.cpp"
	"CacheZone.cpp"
	"CachedReader.cpp"

	"HFSHighLevelVolume.cpp"
	"DiskImage.cpp"
	"LicenseAgreement.cpp"
	"MountPointName.cpp"

	"fastunicodecompare.cpp"
	"unicode_helpers.cpp"
)

list(TRANSFORM SOURCES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/src/")

set(
	PRIVATE_HEADER_FILES
	"fastunicodecompare.hpp"
	"rsrc.hpp"
	"unicode_helpers.hpp"
	"utf8.hpp"
)

list(TRANSFORM PRIVATE_HEADER_FILES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/src/")

set(
	PUBLIC_HEADER_FILES
	"adc.hpp"
	"apm.hpp"
	"AppleDisk.hpp"
	"be.hpp"
	"CachedReader.hpp"
	"CacheZone.hpp"
	"decmpfs.hpp"
	"DiskImage.hpp"
	"dmg.hpp"
	"DMGDecompressor.hpp"
	"DMGDisk.hpp"
	"DMGExtractor.hpp"
	"DMGPartition.hpp"
	"exceptions.hpp"
	"FileReader.hpp"
	"gpt.hpp"
	"GPTDisk.hpp"
	"hfs.hpp"
	"HFSAttributeBTree.hpp"
	"HFSBTree.hpp"
	"HFSBTreeNode.hpp"
	"HFSCatalogBTree.hpp"
	"HFSExtentsOverflowBTree.hpp"
	"HFSFork.hpp"
	"HFSHighLevelVolume.hpp"
	"hfsplus.hpp"
	"HFSVolume.hpp"
	"HFSZlibReader.hpp"
	"LicenseAgreement.hpp"
	"MacBinary.hpp"
	"MemoryReader.hpp"
	"MountPointName.hpp"
	"PartitionedDisk.hpp"
	"Reader.hpp"
	"ResourceFork.hpp"
	"SubReader.hpp"
	"unichar.hpp"
)

list(TRANSFORM PUBLIC_HEADER_FILES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/include/")

add_library(dmg)

target_sources(dmg
	PRIVATE ${SOURCES}

	PRIVATE FILE_SET private_headers TYPE HEADERS
		BASE_DIRS src
		FILES ${PRIVATE_HEADER_FILES}

	PUBLIC FILE_SET public_headers TYPE HEADERS
		BASE_DIRS ${CMAKE_INSTALL_INCLUDEDIR}
		FILES ${PUBLIC_HEADER_FILES}
)
target_compile_features(dmg PRIVATE cxx_std_20)
target_include_directories(dmg SYSTEM INTERFACE ${LIBXML2_INCLUDE_DIR})
target_link_libraries(dmg PRIVATE ZLIB::ZLIB BZip2::BZip2 Iconv::Iconv ${LIBXML2_LIBRARY})

include(GNUInstallDirs)
install(TARGETS dmg
	LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
	ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
	FILE_SET public_headers
)

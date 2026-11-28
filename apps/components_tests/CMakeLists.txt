include_directories(SYSTEM ${GTEST_INCLUDE_DIRS})
include_directories(SYSTEM ${GMOCK_INCLUDE_DIRS})

file(GLOB UNITTEST_SRC_FILES
    main.cpp

    esm/testfixedstring.cpp
    esm/testrefid.cpp
    esm/variant.cpp

    facegen/testcoefficients.cpp
    facegen/testegmfile.cpp
    facegen/testegtfile.cpp
    facegen/testpaths.cpp

    lua/testasync.cpp
    lua/testconfiguration.cpp
    lua/testinputactions.cpp
    lua/testl10n.cpp
    lua/testlua.cpp
    lua/testscriptscontainer.cpp
    lua/testserialization.cpp
    lua/teststorage.cpp
    lua/testuicontent.cpp
    lua/testutilpackage.cpp
    lua/testyaml.cpp

    misc/compression.cpp
    misc/progressreporter.cpp
    misc/testendianness.cpp
    misc/testmathutil.cpp
    misc/testresourcehelpers.cpp
    misc/teststringops.cpp

    nifloader/testbulletnifloader.cpp
    nifloader/testbhkscratch.cpp

    detournavigator/navigator.cpp
    detournavigator/settingsutils.cpp
    detournavigator/recastmeshbuilder.cpp
    detournavigator/gettilespositions.cpp
    detournavigator/recastmeshobject.cpp
    detournavigator/makenavmesh.cpp
    detournavigator/navmeshtilescache.cpp
    detournavigator/tilecachedrecastmeshmanager.cpp
    detournavigator/navmeshdb.cpp
    detournavigator/serialization.cpp
    detournavigator/asyncnavmeshupdater.cpp

    serialization/binaryreader.cpp
    serialization/binarywriter.cpp
    serialization/sizeaccumulator.cpp
    serialization/integration.cpp

    settings/parser.cpp
    settings/shadermanager.cpp
    settings/testvalues.cpp

    shader/parsedefines.cpp
    shader/parsefors.cpp
    shader/parselinks.cpp
    shader/shadermanager.cpp

    sqlite3/db.cpp
    sqlite3/request.cpp
    sqlite3/statement.cpp
    sqlite3/transaction.cpp

    esmloader/load.cpp
    esmloader/esmdata.cpp
    esmloader/record.cpp

    files/conversiontests.cpp
    files/hash.cpp

    toutf8/toutf8.cpp

    esm4/includes.cpp
    esm4/testalternatetexture.cpp
    esm4/testcondition.cpp
    esm4/testcreaturemodel.cpp
    esm4/testcreaturetemplate.cpp
    esm4/testlevelledpick.cpp
    compiler/testfalloutcorpus.cpp

    esm4/testloadactorstats.cpp
    esm4/testloadinventory.cpp
    esm4/testloaddialogue.cpp
    esm4/testloadlvlc.cpp
    esm4/testloadnavm.cpp
    esm4/testloadpack.cpp
    esm4/testloadfact.cpp
    esm4/testloadqust.cpp
    esm4/testloadmesg.cpp
    esm4/testloadperk.cpp
    esm4/testloadrefr.cpp
    esm4/testprimitive.cpp
    esm4/testloadscpt.cpp
    esm4/testscriptcorpus.cpp
    esm4/testwanderpackage.cpp

    falloutav/testactorvalues.cpp
    falloutav/testactorvaluescorpus.cpp
    falloutmessages/testmessagetext.cpp
    falloutchargen/testchargenmenus.cpp

    falloutfaction/testfactions.cpp
    falloutfaction/testfactionscorpus.cpp

    falloutinv/testfalloutinv.cpp

    falloutperk/testfalloutperk.cpp
    falloutperk/testfalloutperkcorpus.cpp
    falloutai/testpackageselection.cpp
    esm4/testpackagecorpus.cpp

    fx/lexer.cpp
    fx/technique.cpp

    esm3/readerscache.cpp
    esm3/testsaveload.cpp
    esm3/testesmwriter.cpp
    esm3/testinfoorder.cpp
    esm3/testcstringids.cpp

    nifosg/testbspline.cpp
    nifosg/testkeyframecontroller.cpp
    nifosg/testkeyframeloader.cpp
    nifosg/testmaterialcolour.cpp
    nifosg/testnifloader.cpp
    nifosg/teststatecontrollers.cpp

    esmterrain/testgridsampling.cpp

    resource/testobjectcache.cpp
    resource/testresourcesystem.cpp

    vfs/testpathutil.cpp

    sceneutil/osgacontroller.cpp
    sceneutil/textkeymap.cpp
    sceneutil/riggeometry.cpp
    sceneutil/testfurnituremarkers.cpp
    sceneutil/testcrtscreen.cpp
    testharness/testscript.cpp

    bsa/testbsafile.cpp
    bsa/testcompressedbsafile.cpp

    nif/node.hpp
    nif/testnode.cpp
    nif/testphysics.cpp
)

source_group(apps\\components-tests FILES ${UNITTEST_SRC_FILES})

openmw_add_executable(components-tests ${UNITTEST_SRC_FILES})

target_link_libraries(components-tests
    GTest::GTest
    GMock::GMock
    components
)

if (WIN32)
    target_sources(components-tests PRIVATE ${CMAKE_SOURCE_DIR}/files/windows/other-apps.manifest)
endif()

# Fix for not visible pthreads functions for linker with glibc 2.15
if (UNIX AND NOT APPLE)
    target_link_libraries(components-tests ${CMAKE_THREAD_LIBS_INIT})
endif()

if (BUILD_WITH_CODE_COVERAGE)
    target_compile_options(components-tests PRIVATE --coverage)
    target_link_libraries(components-tests gcov)
endif()

file(DOWNLOAD
    https://gitlab.com/OpenMW/example-suite/-/raw/8966dab24692555eec720c854fb0f73d108070cd/data/template.omwgame
    ${CMAKE_CURRENT_BINARY_DIR}/data/template.omwgame
    EXPECTED_HASH SHA512=6e38642bcf013c5f496a9cb0bf3ec7c9553b6e86b836e7844824c5a05f556c9391167214469b6318401684b702d7569896bf743c85aee4198612b3315ba778d6
)

target_compile_definitions(components-tests
    PRIVATE OPENMW_DATA_DIR=u8"${CMAKE_CURRENT_BINARY_DIR}/data"
            OPENMW_PROJECT_SOURCE_DIR=u8"${PROJECT_SOURCE_DIR}")

if (MSVC AND PRECOMPILE_HEADERS_WITH_MSVC)
    target_precompile_headers(components-tests PRIVATE
        <boost/program_options/options_description.hpp>

        <gtest/gtest.h>

        <sol/sol.hpp>

        <algorithm>
        <filesystem>
        <fstream>
        <functional>
        <memory>
        <string>
        <vector>
    )
endif()

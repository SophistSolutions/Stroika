# the test files Test.cpp includes, embedded - in this test's target, named (as Tests/CMakeLists.txt names it) from this
# directory's number
cmake_path (GET CMAKE_CURRENT_SOURCE_DIR FILENAME testNumber_)
StroikaEmbedFiles (Test${testNumber_}
    TestFiles/personal.xml
    TestFiles/personal.xsd
    TestFiles/HealthFrameWorks_v3.xml
    TestFiles/ReferenceContent-2012-03.xsd
    TestFiles/ASTM_CCR_V1.xsd
    TestFiles/SampleCCR.ccr
    TestFiles/event-1-0.xsd
)

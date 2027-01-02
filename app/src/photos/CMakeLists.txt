# espresso-photos: the service that receives the photos over the home network
# and decides which one the clock shows. The library is separate from the
# executable so the tests can start the service themselves.
qt_add_library(espresso_photoservice STATIC
    photoservice.h photoservice.cpp photobackup.h photobackup.cpp)
target_include_directories(espresso_photoservice PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(espresso_photoservice PUBLIC espresso_imaging espresso_agenda Qt6::HttpServer Qt6::Concurrent)

# The web page, inside the binary.
set(font ../ui/fonts/Outfit-Variable.ttf)
set_source_files_properties(${font} PROPERTIES QT_RESOURCE_ALIAS web/outfit.ttf)
qt_add_resources(espresso_photoservice web PREFIX "/" FILES
    web/index.html web/style.css web/app.js web/calendar.js web/icon.svg
    web/heic.js web/libheif/libheif.js web/libheif/libheif.wasm ${font})

qt_add_executable(espresso-photos main.cpp)
target_link_libraries(espresso-photos PRIVATE espresso_photoservice)

install(TARGETS espresso-photos RUNTIME DESTINATION bin)

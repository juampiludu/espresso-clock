# Image work with no QML and no screen: color math, the frosted copy, and the
# photo importer with its library on disk. Shared by the app and by
# espresso-photos, the service that receives the photos.
qt_add_library(espresso_imaging STATIC
    colorscience.h colorscience.cpp
    frost.h frost.cpp
    photorender.h photorender.cpp
    photostore.h photostore.cpp
    palettetable.h palettetable.cpp
    slideshow.h slideshow.cpp
)

target_include_directories(espresso_imaging PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(espresso_imaging PUBLIC Qt6::Core Qt6::Gui)

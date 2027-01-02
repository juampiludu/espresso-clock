# The events of the calendar: what one is, when it happens, and the file they
# are kept in. Only Qt Core: shared by espresso-photos, which writes them (they
# are added from its web page), and by the clock, which reads them.
qt_add_library(espresso_agenda STATIC
    agendaevent.h agendaevent.cpp
)

target_include_directories(espresso_agenda PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(espresso_agenda PUBLIC Qt6::Core)

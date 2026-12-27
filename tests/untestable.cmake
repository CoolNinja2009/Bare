# BARE_TESTABLE=OFF: LIB, the library, has neither the variables of bare test nor its functions.
file(STRINGS "${LIB}" found REGEX "BARE_TEST(_REPORT|_OPTIONS|_PICTURE|_FOLDER)?$|bare__(test_|headless_(options|drive|advance|rest|window))")
if(found)
    message(FATAL_ERROR "the library still has: ${found}")
endif()

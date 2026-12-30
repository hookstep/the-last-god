Saves in the byte layout of earlier builds, made by a script. They are kept so that a new build is checked against them: an
existing save must load with everything it carried. Tests/LGCoreTests.cpp ("old saves") reads the files without the engine.

layout-1.0.49-part11-complete.sav,
layout-1.0.50-part3-after-11.sav,
layout-1.0.51-part12-complete.sav      one for each of those builds, with every field of its save class set (the scripts are
                                       not in this repository)
expected.txt                           what the game must make of each, one "<file> <key> <value>" a line
LGSave-<build>.h                       LGSave.h of that build (without the shop, which is not here), read as text by the tests:
                                       every field in it must still be there with its type and its default

When you add a field to the save, old files must still read as they do now.

# Finds wake words in sound, on the device. The words are models for microWakeWord.
idf_component_register(
    SRCS "detector.cpp" "wake_word.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES board_app card_files flash_files)

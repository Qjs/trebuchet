add_executable(treb_tests
    test_main.c
    test_rng.c
    test_physics.c
    test_trebuchet.c
    test_castle.c
    test_castle_genome.c
    test_island.c
    test_placement.c
    test_scatter.c
    test_match.c
    test_shot_log.c
    test_cargo.c
    test_run.c
    test_settings.c
    test_range.c
    test_audio.c
    test_integration.c
)
target_link_libraries(treb_tests PRIVATE treb_core unity::framework)
treb_set_warnings(treb_tests)

add_test(NAME treb.unit COMMAND treb_tests)

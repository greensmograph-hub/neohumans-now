neo_module(combat DEPS core)
target_link_libraries(neo_combat PUBLIC nh_combat)  # the rules themselves, in the top-level combat/ folder

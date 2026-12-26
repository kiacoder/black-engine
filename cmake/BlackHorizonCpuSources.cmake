# Canonical platform-independent Black-Horizon reference sources.
# Native graphics and portable CPU qualification must compile identical code.
set(BLACK_HORIZON_CPU_SOURCES
    engine/black_horizon.cpp
    engine/black_horizon_clustered_lighting.cpp
    engine/black_horizon_shadow_pages.cpp
    engine/black_horizon_local_shadow.cpp
    engine/black_horizon_gi_reference.cpp
    engine/black_horizon_gi_probes.cpp
    engine/black_horizon_weather_environment.cpp
    engine/black_horizon_weather_composition.cpp
    engine/black_horizon_atmosphere.cpp
    engine/black_horizon_normal.cpp
    engine/black_horizon_environment_asset.cpp
    engine/black_horizon_rgbe.cpp
    engine/black_horizon_textured_pbr.cpp
)

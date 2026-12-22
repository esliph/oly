# A plugin of the game's own repository that depends on one of the engine: it builds against the source and the package.
oly_add_plugin(NAME tagger SCHEMA tagger.oly DEPENDS core ecs app PLUGINS essentials2d)

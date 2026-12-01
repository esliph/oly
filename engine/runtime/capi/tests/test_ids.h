#pragma once

// The stable ids of the declarations in test_schema_registry.cpp, which checks each against core::stableIdOf. They are
// literals so that the plain C client (foreign_client.c) uses them as a client in another language would.
#define CAPI_TEST_COMPONENT_IDENTIFIED 0xa59b6bdf7e66a428ull
#define CAPI_TEST_EVENT 0x27e1c91a3e30fc13ull
#define CAPI_TEST_ACTION_JUMP 0xdde30c9474c3ac39ull
#define CAPI_TEST_ACTION_MOVE 0x7f02059fa0618900ull
#define CAPI_TEST_ACTION_AIM 0x9277026b3e07c172ull
#define CAPI_TEST_MACHINE_GAME 0x37569b6b0a77e70bull
#define CAPI_TEST_STATE_MENU 0x28a77f9f6f8bdd76ull
#define CAPI_TEST_STATE_PLAYING 0x64df3359ffa569e1ull
#define CAPI_TEST_UNKNOWN 0x1938fe0c3c07c040ull
#define CAPI_TEST_STRUCT_PAIR 0x09677f30280011ddull
#define CAPI_TEST_ENUM_MODE 0x30700606a1968c5eull

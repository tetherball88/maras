// AwwwApi.h - Awww!'s public API for other SKSE plugins (Awww 2.2.1+). This one file may be copied, changed and used in
// any project, free of charge, without asking (MIT-style: no warranty).
//
// How to get it: at SKSE's kPostLoad register a listener for Awww, and keep the interface Awww sends at kPostPostLoad:
//
//     SKSE::GetMessagingInterface()->RegisterListener("Awww", [](SKSE::MessagingInterface::Message* m) {
//         if (m && m->type == AwwwApi::kInterfaceMessage && m->dataLen == sizeof(void*) && m->data) {
//             auto* i = *static_cast<const AwwwApi::InterfaceV1* const*>(m->data);
//             if (i && i->version >= 1 && i->size >= sizeof(AwwwApi::InterfaceV1)) g_awww = i;
//         }
//     });
//
// No message = an older Awww (or none): nothing to call. Every function may be called from any thread; nothing waits
// on the game. The same three exist in Papyrus (Awww.Refuse / Awww.Allow / Awww.Interrupt).
//
//   Refuse(formId, what, reason, seconds)  from now on these interactions don't start with that actor; the player tries,
//                                          the actor answers in character and the reason shows as a short note (Awww's own
//                                          line when reason is null or ""). seconds <= 0: until Allow (or a save is loaded).
//                                          what: keys separated by commas or spaces, null / "" / "all" = everything:
//                                            scene (the whole pat scene), pat, kiss (every kiss: held, quick and French), french, peck, chin,
//                                            caress, poke, pinch, flick, boop, ears, hug, lap ("Lie with me"), sit ("Sit with
//                                            me"), feetup, thigh; groups: touches (all but scene), kisses, face, actions.
//                                          false = nothing taken (no actor, no known word).
//   Allow(formId, what)                    lifts those refusals (null / "" / "all" = every one). true = there was one.
//   Interrupt(formId, reason, endScene)    stops what just started with that actor (the held touch lets go, a hug ends,
//                                          raised feet come down, you get up from a seat / the lap), or with endScene the
//                                          whole scene; the actor answers in character and the reason shows. Done on the
//                                          next frame. false = no scene with that actor runs now.
//
// Events (SKSE mod events; C++: SKSE::GetModCallbackEventSource(); sender = the actor; people only, never animals):
//   "Awww_SceneStarted"  strArg "v=1;rel=<rel>;lover=0|1;seated=0|1;asleep=0|1"
//   "Awww_TouchStarted"  strArg "v=1;touch=<key>;rel=<rel>;lover=0|1;held=0|1;sit=0|1", numArg = how many of that touch
//                        so far this scene. touch = one of the keys above (kiss = a held kiss, peck = a quick one)
//   "Awww_SceneEnded"    (since 2.0.1) the scene's summary - its keys are in "Awww - API for mod authors.txt"
//   Keys are only ever ADDED at the end of strArg (v stays 1): read them by name.
#pragma once

#include <cstdint>

namespace AwwwApi
{
    inline constexpr std::uint32_t kInterfaceMessage = 0x50415741u;   // 'AWAP' (bytes "AWAP" in memory)
    inline constexpr std::uint32_t kInterfaceVersion = 1;

    struct InterfaceV1
    {
        std::uint32_t version;   // 1 (a later version only adds members at the end)
        std::uint32_t size;      // sizeof the struct Awww filled in
        bool (*Refuse)(std::uint32_t a_formId, const char* a_what, const char* a_reason, float a_seconds);
        bool (*Allow)(std::uint32_t a_formId, const char* a_what);
        bool (*Interrupt)(std::uint32_t a_formId, const char* a_reason, bool a_endScene);
    };
    static_assert(sizeof(InterfaceV1) == 32, "AwwwApi::InterfaceV1 layout");
}

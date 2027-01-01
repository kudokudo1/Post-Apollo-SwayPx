#ifndef PA_MOUSE_LEARN_POLICY_H
#define PA_MOUSE_LEARN_POLICY_H
#include <stdbool.h>
#include <stdint.h>
enum pa_mouse_learn_kind { PA_MOUSE_LEARN_POINTER, PA_MOUSE_LEARN_KEYBOARD };
static inline bool pa_mouse_learn_code(enum pa_mouse_learn_kind kind, uint32_t code) {
    if (kind == PA_MOUSE_LEARN_POINTER) return code >= 275 && code <= 279;
    if (kind != PA_MOUSE_LEARN_KEYBOARD) return false;
    return (code>=2&&code<=13)||(code>=16&&code<=27)||(code>=30&&code<=41)||
        (code>=44&&code<=53)||(code>=59&&code<=68)||(code>=71&&code<=83)||
        code==87||code==88||(code>=183&&code<=194);
}
/* Pure admission: no event is returned unless this is the selected physical
 * device incarnation, in the exact active foreground capture surface. */
static inline bool pa_mouse_learn_event(uint64_t selected, uint64_t observed,
        bool physical, bool foreground, bool pressed, enum pa_mouse_learn_kind kind,
        uint32_t code, bool capability) {
    return selected && selected==observed && physical && foreground && pressed &&
        capability && pa_mouse_learn_code(kind,code);
}
#endif

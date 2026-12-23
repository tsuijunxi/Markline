#include "PlaybackTextFade.h"
#include <cassert>
int main() {
    md::PlaybackTextFade fade;
    md::PlaybackFrame frame;
    frame.sourceEnd = 1;
    frame.visualUnits.push_back({{0,0,10,20},0,1,1,false,false,{}});
    fade.observe(frame, true, .3);
    assert(fade.active() && fade.opacity()[0].alpha == 0);
    fade.advance(.1);
    frame.sourceEnd = 2;
    frame.visualUnits.push_back({{10,0,10,20},1,2,2,false,false,{}});
    fade.observe(frame, true, .3);
    auto alpha = fade.opacity();
    assert(alpha.size() == 2 && alpha[0].alpha > .3 && alpha[0].alpha < .34 && alpha[1].alpha == 0);
    fade.advance(.21); fade.observe(frame, true, .3);
    assert(fade.entries().size() == 1); // Older animation finishes independently.
    fade.advance(.1); fade.observe(frame, true, .3);
    assert(!fade.active()); // Observing the same publication never replays old text.
    fade.reset(1);
    frame.visualUnits = {{{0,0,20,20},0,2,1,false,false,{}}}; frame.sourceEnd = 2;
    fade.observe(frame, true, .3); assert(!fade.active()); // Extended stable cluster.
    frame.visualUnits = {{{0,0,10,20},2,3,1,false,false,{}}}; frame.sourceEnd = 3;
    fade.observe(frame, false, .3); assert(!fade.active());
}

#include "ota_rollback.h"

namespace rollback {

static Decision refuse(uint16_t code, const char* err) {
    Decision d;
    d.code = code;
    d.err = err;
    return d;
}

Decision decide(const Inputs& in, const FwIdent& running) {
    if (!in.haveSnapshot) return refuse(503, "not_ready");
    if (in.carBusy) return refuse(409, "car_busy");
    if (in.restartPending) return refuse(409, "restart_pending");
    if (!in.canRollback) return refuse(409, "no_rollback");
    // Unknown what is in the other slot (scan not finished): try again shortly.
    if (in.otherImage && !in.otherScanned) return refuse(503, "busy");
    if (!in.runningPending && in.otherKnown && in.otherNet == 0 && !in.force) return refuse(409, "no_net");
    const bool modeChange = in.otherKnown && fwIdentModeChange(running, in.otherMode, in.otherCanTx);
    // Change of operating mode or of the ability to transmit on CAN: separate consent (mode=1).
    if (modeChange && !in.modeOk) return refuse(409, "mode_change");
    // The same rule as "cantx on": a change of the ability to transmit only from the device's own network.
    if (modeChange && !in.peerAp) return refuse(403, "ap_only");
    Decision d;
    // Rejecting a pending program goes back to the previous one, which already ran in its mode: no marker.
    d.modeMark = !in.runningPending && modeChange;
    return d;
}

}  // namespace rollback

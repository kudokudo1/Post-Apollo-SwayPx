# Company: physical-choice receipt, candidate only

Default-off even in a test build. To opt into candidate-intent observation, compile with Meson `-Dsd-company-local-intent-receipt=true` and explicitly set `POST_APOLLO_COMPANY_LOCAL_INTENT_RECEIPT=1` for that disposable session. The existing separate physical pairing opt-in `POST_APOLLO_STAGE_DIRECTOR_COMPANY_PAIRING=1` is still required. No option here enables embedding or input. The regular standalone map path remains unchanged; a refused candidate does not stop the attached launcher.

The compositor issues provenance after its existing same-seat libinput physical hit selects the native Company host. The current bound, typed launch-intent request may consume that choice once within three seconds. Exact role, surface, selection epoch and geometry revision must match. Seat lifetime is observed through its native destroy signal; selection loss and explicit Close flow through the existing revoke owner. Choice generation is compositor-only, monotonically increases across resets, and is never supplied by a client. Expiration is checked on consumption and does not need a background timer.

The recorded choice is not an actor/scene/input lease. This source patch adds no protocol messages, does not change the digest manifest, does not enable the experimental scene setter, and does not attempt ordinary physical pointer or keyboard delivery. Operator-reviewed actor identity and a separate current actor/scene lease are still required.

Focused refusal tests: `cc -std=c11 -Wall -Wextra -Werror -Iinclude tests/company_local_receipt.c -o /tmp/company-local-receipt && /tmp/company-local-receipt`. The test covers early, replayed, ambiguous, mismatched, expired, and cleared receipts. It does not emulate a physical gesture.

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Public half of the release signing key (ECDSA P-256). Over-the-air images
// must carry a signature made with the matching private key, which lives only
// in the release environment's OTA_SIGNING_KEY secret (and the maintainer's
// backup). Replacing this key means older firmware can't take new updates.
#define OTA_SIGNING_PUBKEY_PEM \
    "-----BEGIN PUBLIC KEY-----\n" \
    "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEDcjKO3r/ZiWU1hBbZMdWTYxNx0/d\n" \
    "qlkmihbdKuBRD5TtG6HYuqtbDAcq0FPmsVYeoy0I0y5g7VN1rhaBQ56qKQ==\n" \
    "-----END PUBLIC KEY-----\n"

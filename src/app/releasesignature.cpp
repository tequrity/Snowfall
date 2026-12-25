#include "releasesignature.h"

#include <monocypher-ed25519.h>

namespace Snowfall
{
namespace Update
{

QList<QByteArray> trustedReleaseKeys()
{
#ifdef SNOWFALL_UPDATE_E2E
    // Updater end-to-end test builds only (CMake SNOWFALL_UPDATE_E2E, never set for packages): tests/update-e2e
    // signs its fake releases with a throwaway key made for each run.
    if (const QByteArray key = qgetenv("SNOWFALL_TEST_RELEASE_KEY"); !key.isEmpty()) {
        return {key};
    }
#endif
    return {
        QByteArrayLiteral("cVSz69z3lRq+v3w490fJaMl9Al1dq/r9Jxmz61w0ZsA="), // release key 1 (since 1.5.0)
    };
}

namespace
{
// Strict base64: anything else (spaces inside, URL alphabet, wrong length) is rejected, not repaired.
QByteArray decodeExact(const QByteArray &text, qsizetype size)
{
    const auto r = QByteArray::fromBase64Encoding(text.trimmed(), QByteArray::AbortOnBase64DecodingErrors);
    return r && r.decoded.size() == size ? r.decoded : QByteArray();
}
} // namespace

bool verifyReleaseSignature(const QByteArray &message, const QByteArray &signatureBase64, const QList<QByteArray> &publicKeysBase64)
{
    const QByteArray sig = decodeExact(signatureBase64, 64);
    if (sig.isEmpty()) {
        return false;
    }
    for (const QByteArray &keyText : publicKeysBase64) {
        const QByteArray key = decodeExact(keyText, 32);
        if (!key.isEmpty()
            && crypto_ed25519_check(reinterpret_cast<const uint8_t *>(sig.constData()), reinterpret_cast<const uint8_t *>(key.constData()),
                                    reinterpret_cast<const uint8_t *>(message.constData()), size_t(message.size()))
                == 0) {
            return true;
        }
    }
    return false;
}

} // namespace Update
} // namespace Snowfall

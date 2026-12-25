// Test helper for tests/package/sign-roundtrip.sh: checks a file's SHA256SUMS.sig with the program's own verifier
// and a public key given on the command line (only this helper takes a key from outside; the program never does).
// sigverify <file> <file.sig> <public key base64>  →  exit 0 valid, 1 invalid, 2 usage
#include "releasesignature.h"

#include <QFile>

#include <cstdio>

int main(int argc, char **argv)
{
    if (argc != 4) {
        std::fprintf(stderr, "usage: sigverify <file> <file.sig> <public-key-base64>\n");
        return 2;
    }
    QFile message(QString::fromLocal8Bit(argv[1])), sig(QString::fromLocal8Bit(argv[2]));
    if (!message.open(QIODevice::ReadOnly) || !sig.open(QIODevice::ReadOnly)) {
        std::fprintf(stderr, "sigverify: cannot read the files\n");
        return 2;
    }
    const bool ok = Snowfall::Update::verifyReleaseSignature(message.readAll(), sig.readAll(), {QByteArray(argv[3])});
    std::printf("%s\n", ok ? "valid" : "invalid");
    return ok ? 0 : 1;
}

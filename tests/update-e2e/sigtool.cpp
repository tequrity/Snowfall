// Signing helper of the updater end-to-end tests (built only with CMake SNOWFALL_UPDATE_E2E=ON): makes throwaway
// Ed25519 keys and signs fake SHA256SUMS files the way snowfall.sh signs real releases (base64 of the raw 64-byte
// signature, one line). Monocypher, so the suite needs no openssl in the distribution containers.
//   snowfall-e2e-sigtool keygen <secret file>      → prints the public key (base64)
//   snowfall-e2e-sigtool sign <secret file> <file> → prints the signature (base64)
#include <monocypher-ed25519.h>

#include <QByteArray>
#include <QFile>

#include <cstdio>

static int usage()
{
    std::fprintf(stderr, "usage: snowfall-e2e-sigtool keygen <secret> | sign <secret> <file>\n");
    return 2;
}

int main(int argc, char **argv)
{
    const QByteArray cmd = argc > 1 ? QByteArray(argv[1]) : QByteArray();
    if (cmd == "keygen" && argc == 3) {
        QFile random(QStringLiteral("/dev/urandom"));
        QByteArray seed;
        if (random.open(QIODevice::ReadOnly)) {
            seed = random.read(32);
        }
        if (seed.size() != 32) {
            std::fprintf(stderr, "sigtool: no randomness\n");
            return 1;
        }
        QByteArray secret(64, 0), pub(32, 0);
        crypto_ed25519_key_pair(reinterpret_cast<uint8_t *>(secret.data()), reinterpret_cast<uint8_t *>(pub.data()),
                                reinterpret_cast<uint8_t *>(seed.data()));
        QFile out(QString::fromLocal8Bit(argv[2]));
        if (!out.open(QIODevice::WriteOnly) || out.write(secret.toBase64()) < 0) {
            std::fprintf(stderr, "sigtool: cannot write the secret key\n");
            return 1;
        }
        std::printf("%s\n", pub.toBase64().constData());
        return 0;
    }
    if (cmd == "sign" && argc == 4) {
        QFile keyFile(QString::fromLocal8Bit(argv[2])), message(QString::fromLocal8Bit(argv[3]));
        if (!keyFile.open(QIODevice::ReadOnly) || !message.open(QIODevice::ReadOnly)) {
            std::fprintf(stderr, "sigtool: cannot read the files\n");
            return 1;
        }
        const QByteArray secret = QByteArray::fromBase64(keyFile.readAll().trimmed());
        const QByteArray text = message.readAll();
        if (secret.size() != 64) {
            std::fprintf(stderr, "sigtool: bad secret key\n");
            return 1;
        }
        QByteArray sig(64, 0);
        crypto_ed25519_sign(reinterpret_cast<uint8_t *>(sig.data()), reinterpret_cast<const uint8_t *>(secret.constData()),
                            reinterpret_cast<const uint8_t *>(text.constData()), size_t(text.size()));
        std::printf("%s", sig.toBase64().constData()); // no newline, like snowfall.sh
        return 0;
    }
    return usage();
}

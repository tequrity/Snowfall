// Release signatures: SHA256SUMS of every release (from 1.5.0) is signed with an offline Ed25519 key; the signature
// is SHA256SUMS.sig (base64 of the raw 64-byte RFC 8032 signature, one line). The program trusts only the public
// keys built into it, so a replaced SHA256SUMS on GitHub can never make it install a foreign package.
#pragma once

#include <QByteArray>
#include <QList>

namespace Snowfall
{
namespace Update
{
/// Public keys (base64 of the 32 raw bytes) this build trusts. Key rotation: a new key is added one release
/// before the old one is retired (docs/dev/release-signing.md). Never read from the environment or a file.
QList<QByteArray> trustedReleaseKeys();

/// Whether `signatureBase64` (surrounding whitespace ignored) is a valid Ed25519 signature of exactly `message`
/// by any of `publicKeysBase64`. False on anything malformed.
bool verifyReleaseSignature(const QByteArray &message, const QByteArray &signatureBase64, const QList<QByteArray> &publicKeysBase64);
} // namespace Update
} // namespace Snowfall

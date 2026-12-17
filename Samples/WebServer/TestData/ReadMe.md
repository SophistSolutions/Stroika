# Samples/WebServer test data

A certificate chain for tests: the same one as the Cryptography test's (Tests/33, its `kRootCertPEM_`, ... constants), made
once with openssl - EC P-256 keys, valid 100 years, so nothing here expires.

- **localhost.pem**: a private key, its certificate for localhost (and 127.0.0.1), and the intermediate CA that issued that
  certificate - what `--pem` takes, as a CA's key file and `fullchain.pem` together would be.
- **root.pem**: the root CA that issued the intermediate - for a client to trust, as with `curl --cacert root.pem`.

A client that trusts only root.pem verifies the server's certificate only if the server sends the intermediate with it, as a
CA-issued certificate needs. Build/Scripts/RegressionTests checks just that: it runs the sample with `--pem localhost.pem`,
and fetches a page with `curl --cacert root.pem`.

These keys are for tests only - they are public, here - and must never secure a real server.

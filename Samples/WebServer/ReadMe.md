
# WebServer Stroika Sample

Simple example of how to use the web server framework, including routers, interceptors, FileSystemRequestHandler (http serve content from filesystem), etc.

This can easily be integrated with the service framework (see Service framework sample, or the HTMLUI sample).

To test this example:
  - Run the service (under the debugger if you wish)
    ~~~bash
    # assumes cd to StroikaSourceRoot directory - top level of repo
    # assumes you built CONFIGURATION=Debug

    ./Builds/Debug/Samples-WebServer/WebServer -h
    ./Builds/Debug/Samples-WebServer/WebServer --quit-after 60
    ~~~
  - Then in another window, while the above is running
    ~~~bash
    curl  http://localhost:8080/
    curl  http://localhost:8080/FRED
    curl -H "Content-Type: application/json" -X POST -d '{"AppState":"see-echoed"}' http://localhost:8080/SetAppState
    curl  http://localhost:8080/Files/index.html -v
    # OR      (to see error handling)
    curl  http://localhost:8080/Files/filenotfound.html -v
    ~~~
  - Or HTTPS: run it with --https (a self-signed certificate for localhost, made as it starts - so curl needs -k, and a
    browser warns)
    ~~~bash
    ./Builds/Debug/Samples-WebServer/WebServer --https --quit-after 60
    curl -k https://localhost:8080/
    ~~~
  - Or HTTPS with a real certificate: give --pem the PEM file(s) holding its private key, its certificate, and the
    intermediate certificates its CA issued it through (a CA's `fullchain.pem` has the certificates in that order; the key
    may be in the same file or another, and --pem may be given more than once). The intermediates are sent with the
    certificate, so a client that trusts only the CA's root can verify it
    ~~~bash
    ./Builds/Debug/Samples-WebServer/WebServer --pem mydomain.key --pem fullchain.pem --quit-after 60
    curl --cacert root.pem https://mydomain.example.com:8080/
    ~~~
  - Or try --pem with the test chain in [TestData](TestData/ReadMe.md): a certificate for localhost, issued through an
    intermediate CA by a test root CA (the regression tests run just this)
    ~~~bash
    ./Builds/Debug/Samples-WebServer/WebServer --pem Samples/WebServer/TestData/localhost.pem --quit-after 60
    curl --cacert Samples/WebServer/TestData/root.pem https://localhost:8080/
    ~~~

Source Code:
 - [Sources/WebServer.cpp](Sources/WebServer.cpp)
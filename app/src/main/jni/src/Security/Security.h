#ifndef SECURITY_H
#define SECURITY_H

#include <string>
#include <array>
#include <vector>

class Security {
private:
    // Obfuscated URL components
    static const std::array<std::array<uint8_t, 16>, 8> URL_PARTS;
    static const std::array<uint8_t, 32> MASTER_KEY;
    
    // Security methods
    static std::string generateDynamicURL();
    static std::string createSecureSignature(const std::string& data);
    static std::string encryptXOR(const std::string& data, const std::string& key);
    static std::string decryptXOR(const std::string& data, const std::string& key);
    static std::string extractKey(const std::string& publicKey);
    static bool validateResponse(const std::string& response);
    
    // Anti-tampering
    static void checkIntegrity();
    static void detectBinaryModification();
    
public:
    static std::string getSecureURL();
    static std::string encryptRequest(const std::string& key, const std::string& hwid);
    static std::string decryptResponse(const std::string& response, const std::string& publicKey);
    static bool initialize();
};

#endif
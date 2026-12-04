#include "URLManager.h"
#include <chrono>
#include <sstream>
#include <iomanip>
#include <openssl/sha.h>
#include <android/log.h>

#define LOG_TAG "URLManager"

// URL fragments stored in multiple formats
const std::string URLManager::fragments[6] = {
    "\x68\x74\x74\x70\x73\x3a\x2f\x2f", // "https://"
    "\x61\x70\x69\x2e",                 // "api."
    "\x73\x65\x63\x75\x72\x65\x2d",     // "secure-"
    "\x61\x75\x74\x68\x2e",             // "auth."
    "\x73\x65\x72\x76\x65\x72\x2e",     // "server."
    "\x63\x6f\x6d\x2f\x76\x33\x2f"      // "com/v3/"
};

std::string URLManager::getTimeToken() {
    auto now = std::chrono::system_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()).count();
    
    std::stringstream ss;
    ss << std::hex << ms;
    return ss.str().substr(0, 16);
}

std::string URLManager::getSessionHash() {
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::duration_cast<std::chrono::seconds>(
        now.time_since_epoch()).count();
    
    unsigned char hash[SHA256_DIGEST_LENGTH];
    std::string data = std::to_string(time) + "SALT_2024_SECURE";
    
    SHA256_CTX sha256;
    SHA256_Init(&sha256);
    SHA256_Update(&sha256, data.c_str(), data.length());
    SHA256_Final(hash, &sha256);
    
    std::stringstream ss;
    for(int i = 0; i < 12; i++) {
        ss << std::hex << std::setw(2) << std::setfill('0') << (int)hash[i];
    }
    
    return ss.str();
}

std::string URLManager::rotateURL(const std::string& baseURL) {
    std::string result = baseURL;
    int rotation = std::chrono::system_clock::now().time_since_epoch().count() % 26;
    
    for(char& c : result) {
        if(c >= 'a' && c <= 'z') {
            c = 'a' + (c - 'a' + rotation) % 26;
        } else if(c >= 'A' && c <= 'Z') {
            c = 'A' + (c - 'A' + rotation) % 26;
        }
    }
    
    return result;
}

std::string URLManager::applyObfuscation(const std::string& url) {
    std::string result = url;
    
    // XOR obfuscation
    char xorKey = 0xAA;
    for(char& c : result) {
        c ^= xorKey;
        xorKey = (xorKey * 13 + 17) & 0xFF;
    }
    
    return result;
}

std::string URLManager::getAuthURL() {
    // Build URL from fragments
    std::string url;
    for(int i = 0; i < 6; i++) {
        url += fragments[i];
    }
    
    // Add dynamic parameters
    url += "authenticate?t=" + getTimeToken() + 
           "&s=" + getSessionHash() + 
           "&v=3.0";
    
    // Apply security transformations
    url = rotateURL(url);
    url = applyObfuscation(url);
    
    return url;
}

std::string URLManager::getUpdateURL() {
    std::string url = fragments[0] + fragments[1] + "update." + fragments[4] + fragments[5];
    url += "check?t=" + getTimeToken();
    return rotateURL(url);
}

std::string URLManager::getHashURL() {
    std::string url = fragments[0] + fragments[1] + "hash." + fragments[4] + fragments[5];
    url += "verify?t=" + getTimeToken();
    return rotateURL(url);
}
#ifndef URLMANAGER_H
#define URLMANAGER_H

#include <string>
#include <chrono>

class URLManager {
private:
    // Hidden URL fragments in different formats
    static const std::string fragments[6];
    
    // Dynamic components
    static std::string getTimeToken();
    static std::string getSessionHash();
    static std::string rotateURL(const std::string& baseURL);
    static std::string applyObfuscation(const std::string& url);
    
public:
    static std::string getAuthURL();
    static std::string getUpdateURL();
    static std::string getHashURL();
    static bool verifyURL(const std::string& url);
};

#endif
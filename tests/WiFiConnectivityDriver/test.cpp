#include <time.h>
/**
 * @file test.cpp
 * @brief Host unit tests for the WiFiConnectivityDriver component.
 *
 * Validates connection management, reconnection intervals, and network state.
 */

#include "Arduino.h"
#include "WiFi.h"
#include "WiFiClientSecure.h"
#include "WiFiConnectivityDriver.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <type_traits>

static_assert(!std::is_copy_constructible_v<WiFiConnectivityDriver>);
static_assert(!std::is_copy_assignable_v<WiFiConnectivityDriver>);
static_assert(!std::is_move_constructible_v<WiFiConnectivityDriver>);
static_assert(!std::is_move_assignable_v<WiFiConnectivityDriver>);

void testSecureSocketRequiresCaCertificate() {
    WiFiClientSecure::resetMockState();
    WiFiConnectivityDriver driver("test_ssid", "test_password");
    assert(driver.getSecureNetworkSocket() == nullptr);
    assert(!driver.configureSecureSocket(nullptr));
    assert(!driver.configureSecureSocket(""));
    assert(driver.getSecureNetworkSocket() == nullptr);

    const char caCertificate[] = "-----BEGIN CERTIFICATE-----\ntest\n-----END CERTIFICATE-----";
    assert(driver.configureSecureSocket(caCertificate));
    assert(driver.getSecureNetworkSocket() != nullptr);
    assert(driver.getSecureNetworkSocket()->isCertificateValidationEnabled());
    assert(WiFiClientSecure::lastCaCertificate == caCertificate);
    assert(!WiFiClientSecure::insecureModeEnabled);
}

void testInsecureSocketConfigurationExplicitlyDisablesValidation() {
    WiFiClientSecure::resetMockState();
    WiFiConnectivityDriver driver("test_ssid", "test_password");
    assert(driver.getSecureNetworkSocket() == nullptr);
    assert(driver.configureInsecureSocket());
    assert(driver.getSecureNetworkSocket() != nullptr);
    assert(!driver.getSecureNetworkSocket()->isCertificateValidationEnabled());
    assert(WiFiClientSecure::insecureModeEnabled);
    assert(WiFiClientSecure::lastCaCertificate == nullptr);
}

void testCredentialsAreCopiedBeforeTheirSourceBuffersChange() {
    WiFiClass::resetMockState();
    char ssid[] = "MutableSSID";
    char password[] = "MutablePassword";
    WiFiConnectivityDriver driver(ssid, password);

    std::strcpy(ssid, "ChangedSSID");
    std::strcpy(password, "ChangedPassword");
    driver.connect();

    assert(driver.isConfigurationValid());
    assert(WiFiClass::lastBeginSsid == "MutableSSID");
    assert(WiFiClass::lastBeginPassword == "MutablePassword");
}

void testCredentialLengthBoundariesAndInvalidValues() {
    char maximumSsid[WiFiConnectivityDriver::MAX_NETWORK_SSID_LENGTH + 1];
    std::memset(maximumSsid, 's', sizeof(maximumSsid) - 1);
    maximumSsid[sizeof(maximumSsid) - 1] = '\0';
    char maximumPassphrase[WiFiConnectivityDriver::MAX_NETWORK_PASSWORD_LENGTH];
    std::memset(maximumPassphrase, 'p', sizeof(maximumPassphrase) - 1);
    maximumPassphrase[sizeof(maximumPassphrase) - 1] = '\0';
    WiFiConnectivityDriver boundaryDriver(maximumSsid, maximumPassphrase);
    assert(boundaryDriver.isConfigurationValid());

    char maximumHexadecimalPsk[WiFiConnectivityDriver::MAX_NETWORK_PASSWORD_LENGTH + 1];
    std::memset(maximumHexadecimalPsk, 'a', sizeof(maximumHexadecimalPsk) - 1);
    maximumHexadecimalPsk[sizeof(maximumHexadecimalPsk) - 1] = '\0';
    WiFiConnectivityDriver pskDriver(maximumSsid, maximumHexadecimalPsk);
    assert(pskDriver.isConfigurationValid());

    char invalidHexadecimalPsk[WiFiConnectivityDriver::MAX_NETWORK_PASSWORD_LENGTH + 1];
    std::memset(invalidHexadecimalPsk, 'g', sizeof(invalidHexadecimalPsk) - 1);
    invalidHexadecimalPsk[sizeof(invalidHexadecimalPsk) - 1] = '\0';
    WiFiConnectivityDriver invalidPskDriver(maximumSsid, invalidHexadecimalPsk);
    assert(!invalidPskDriver.isConfigurationValid());

    char oversizedSsid[WiFiConnectivityDriver::MAX_NETWORK_SSID_LENGTH + 2];
    std::memset(oversizedSsid, 's', sizeof(oversizedSsid) - 1);
    oversizedSsid[sizeof(oversizedSsid) - 1] = '\0';
    WiFiClass::resetMockState();
    WiFiConnectivityDriver invalidDriver(oversizedSsid, "");
    assert(!invalidDriver.isConfigurationValid());
    invalidDriver.connect();
    assert(!invalidDriver.waitForConnection(0));
    assert(WiFiClass::beginCallCount == 0);

    char oversizedPassword[WiFiConnectivityDriver::MAX_NETWORK_PASSWORD_LENGTH + 2];
    std::memset(oversizedPassword, 'p', sizeof(oversizedPassword) - 1);
    oversizedPassword[sizeof(oversizedPassword) - 1] = '\0';
    WiFiConnectivityDriver oversizedPasswordDriver("Network", oversizedPassword);
    assert(!oversizedPasswordDriver.isConfigurationValid());

    WiFiConnectivityDriver openNetworkDriver("OpenNetwork", "");
    assert(openNetworkDriver.isConfigurationValid());
    WiFiConnectivityDriver nullPasswordDriver("Network", nullptr);
    assert(!nullPasswordDriver.isConfigurationValid());
}

int main() {
    std::printf("Running WiFiConnectivityDriver tests...\n");

    // Reset mock state
    WiFiClass::resetMockState();

    // Test 1: Constructor initializes with correct credentials
    {
        WiFiConnectivityDriver driver("TestSSID", "TestPassword");
        assert(WiFiClass::beginCallCount == 0); // connect() not called yet
        assert(WiFiClass::lastBeginSsid == "");
        std::printf("  [PASS] Constructor initializes without connecting\n");
    }

    // Test 2: connect() initiates WiFi connection
    {
        WiFiConnectivityDriver driver("MySSID", "MyPassword");
        driver.connect();
        assert(WiFiClass::beginCallCount == 1);
        assert(WiFiClass::lastBeginSsid == "MySSID");
        assert(WiFiClass::lastBeginPassword == "MyPassword");
        std::printf("  [PASS] connect() initiates WiFi connection\n");
    }

    // Test 3: isConnected() returns current status
    {
        WiFi.setStatus(WL_DISCONNECTED);
        WiFiConnectivityDriver driver("SSID", "PASS");
        assert(driver.isConnected() == false);

        WiFi.setStatus(WL_CONNECTED);
        assert(driver.isConnected() == true);
        std::printf("  [PASS] isConnected() returns current status\n");
    }

    // Test 4: canTransmit() delegates to isConnected()
    {
        WiFi.setStatus(WL_DISCONNECTED);
        WiFiConnectivityDriver driver("SSID", "PASS");
        assert(driver.canTransmit() == false);

        WiFi.setStatus(WL_CONNECTED);
        assert(driver.canTransmit() == true);
        std::printf("  [PASS] canTransmit() delegates to isConnected()\n");
    }

    // Test 5: transmit() always returns false
    {
        WiFiConnectivityDriver driver("SSID", "PASS");
        assert(driver.transmit("topic", "data") == false);
        std::printf("  [PASS] transmit() always returns false\n");
    }

    // Test 6: Reconnect interval management
    {
        WiFiConnectivityDriver driver("SSID", "PASS");
        assert(driver.getReconnectInterval() == 10000); // Default
        driver.setReconnectInterval(5000);
        assert(driver.getReconnectInterval() == 5000);
        driver.setReconnectInterval(30000);
        assert(driver.getReconnectInterval() == 30000);
        std::printf("  [PASS] Reconnect interval management\n");
    }

    // Test 7: getWiFiStatus() returns raw status
    {
        WiFiConnectivityDriver driver("SSID", "PASS");
        WiFi.setStatus(WL_NO_SSID_AVAIL);
        assert(driver.getWiFiStatus() == WL_NO_SSID_AVAIL);

        WiFi.setStatus(WL_CONNECTED);
        assert(driver.getWiFiStatus() == WL_CONNECTED);
        std::printf("  [PASS] getWiFiStatus() returns raw status\n");
    }

    // Test 8: disconnect() clears connection
    {
        WiFi.setStatus(WL_CONNECTED);
        WiFiConnectivityDriver driver("SSID", "PASS");
        driver.disconnect();
        assert(WiFi.status() == WL_DISCONNECTED);
        std::printf("  [PASS] disconnect() clears connection\n");
    }

    // Test 9: getLocalIpAddress() returns IP
    {
        WiFiConnectivityDriver driver("SSID", "PASS");
        WiFi.setLocalIP(IPAddress(192, 168, 1, 100));
        IPAddress ip = driver.getLocalIpAddress();
        assert(ip.isSet() == true);
        std::printf("  [PASS] getLocalIpAddress() returns IP\n");
    }

    // Test 10: getSignalStrengthInDbm() returns RSSI
    {
        WiFiConnectivityDriver driver("SSID", "PASS");
        WiFi.setSignalStrength(-65);
        assert(driver.getSignalStrengthInDbm() == -65);
        std::printf("  [PASS] getSignalStrengthInDbm() returns RSSI\n");
    }

    // Test 11: connect() respects reconnect interval
    {
        fakeMillis = 10000;
        WiFi.setStatus(WL_DISCONNECTED);
        WiFiClass::resetMockState();
        WiFiConnectivityDriver driver("SSID", "PASS");
        driver.setReconnectInterval(5000);

        driver.connect();
        int afterFirstConnect = WiFiClass::beginCallCount;
        assert(afterFirstConnect >= 1);

        fakeMillis = 12000; // Within interval (10000 + 2000)
        driver.connect();
        assert(WiFiClass::beginCallCount == afterFirstConnect); // Not retried

        fakeMillis = 16000; // Past interval (10000 + 6000)
        driver.connect();
        assert(WiFiClass::beginCallCount == afterFirstConnect + 1); // Retried
        std::printf("  [PASS] connect() respects reconnect interval\n");
    }

    testSecureSocketRequiresCaCertificate();
    std::printf("  [PASS] Validated TLS socket requires a CA certificate\n");
    testInsecureSocketConfigurationExplicitlyDisablesValidation();
    std::printf("  [PASS] Insecure TLS socket requires explicit configuration\n");
    testCredentialsAreCopiedBeforeTheirSourceBuffersChange();
    std::printf("  [PASS] Wi-Fi credentials are owned by the driver\n");
    testCredentialLengthBoundariesAndInvalidValues();
    std::printf("  [PASS] Wi-Fi credential size limits are enforced\n");

    std::printf("All WiFiConnectivityDriver tests passed successfully!\n");
    return 0;
}

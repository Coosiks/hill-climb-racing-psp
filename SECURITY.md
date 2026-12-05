# Security Policy

## Supported Versions

| Version | Supported |
| :--- | :--- |
| `1.0.x` / `main` | Yes |

## Reporting a Vulnerability or Legal/IP Concern

This project is an offline native game port and does not expose network services, telemetry endpoints, or credential storage. However, issues related to:

- Memory safety bugs (buffer overflows, out-of-bounds reads/writes in save parsing `HCRS` or `.tex`/`.cfg` loaders),
- Build or asset-conversion script safety (`tools/*.py`), or
- Accidental inclusion of proprietary assets or sensitive data

can be reported privately by opening a GitHub Security Advisory via the **Security** tab of this repository, or by opening an issue if the matter is non-sensitive.

Please include reproduction steps, affected file paths, and (if applicable) a minimal test case.

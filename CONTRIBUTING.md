# Contributing to MiniKraft

Thank you for your interest in contributing to MiniKraft! This document provides guidelines and instructions for contributing.

## Getting Started

1. Fork the repository
2. Clone your fork: `git clone https://github.com/your-username/minikraft.git`
3. Create a branch: `git checkout -b feature/your-feature-name`
4. Make your changes
5. Test your changes: `python3 build.py all`
6. Commit your changes: `git commit -m "Add your feature"`
7. Push to your fork: `git push origin feature/your-feature-name`
8. Open a Pull Request

## Development Setup

See the [README.md](README.md) for installation instructions and quick start guide.

## Code Style

- Follow the existing code style in the repository
- Use meaningful variable and function names
- Add comments for complex logic
- Keep functions focused and reasonably sized

## Testing

Before submitting a PR, please:

1. Build successfully: `python3 build.py build`
2. Run in QEMU: `python3 build.py run`
3. Test the echo server if networking changes were made: `python3 build.py --echo`

## What to Contribute

We welcome contributions in the following areas:

- **Bug fixes**: Fix issues in the open-source foundation
- **Documentation**: Improve README, add examples, clarify architecture
- **Features**: Add new features to the core unikernel (keeping in mind proprietary components are separate)
- **Testing**: Add test cases, improve benchmarking
- **Build system**: Improve `build.py` or add new build options

## What NOT to Contribute

Please note that the following are proprietary and not part of this open-source repository:

- Metamorphic compiler implementations
- Micro-slicing algorithms
- PSADBW-Blockchain reliability layers
- Advanced SIMD optimizations beyond basic usage
- Left-Right Threading implementations

If you have ideas for these areas, please contact the maintainers directly.

## Pull Request Process

1. Ensure your code follows the existing style
2. Update documentation if needed
3. Add tests if applicable
4. Ensure all tests pass
5. Write a clear PR description explaining:
   - What changes were made
   - Why they were made
   - How to test them

## Questions?

If you have questions, please open an issue with the `question` label.

## License

By contributing, you agree that your contributions will be licensed under the BSD 3-Clause License.

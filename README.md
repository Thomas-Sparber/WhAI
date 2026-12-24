# WhAI (Whitebox AI) 🧠

> **Because you shouldn't need a datacenter to understand how your AI thinks.**

WhAI (=Whitebox AI) is an experimental, high-performance LLM architecture written in pure C++. Unlike modern "Blackbox" neural networks, WhAI aims for total transparency, allowing users to trace generated answers back to their original training sources.

## 🚀 Key Features

* **True Whitebox Architecture:** No hidden layers, no mysterious weights. Trace every generated token back to the exact source documents.
* **Zero Dependency Hell:** Built in modern C++. The only external dependencies are `libcurl` (for the crawler), `OpenMP` (for multi-core acceleration) and `tinyhtmlpp` (my own HTML parser). No heavy Python stacks or CUDA-toolkits required.
* **All-in-One Engine:** Integrated web crawler, tokenizer, vector-clustering system, and generation engine in a single lightweight binary.
* **Performance First:** Highly optimized C++17 code. Capable of crawling, parsing, and clustering 15 Wikipedia articles in **~13 seconds** on a standard consumer laptop.

## 🛑 Motivation: Why WhAI?

This project was born out of a critique of the current state of AI development:

1.  **Hardware Overkill:** The industry standard is to "throw more GPUs" at efficiency problems. WhAI proves that massive performance gains are possible through algorithmic optimization and "bare metal" programming.
2.  **The Python Overhead:** While Python is great for prototyping, the overhead in massive AI stacks is significant. WhAI returns to C++ for maximum efficiency and control.
3.  **Statistics > Neural Networks:** WhAI operates on the philosophy that language can be described through pure, transparent statistics and hierarchical clustering rather than opaque neural nodes.

## ⚙️ How it Works

WhAI organizes knowledge into multiple **Brain Levels**. 

1.  **Ingestion:** The crawler fetches raw text.
2.  **Clustering:** Words are grouped into initial clusters (e.g., for "a b c d", clusters like `[a, b]` with context `(a, b, c, d)` are created).
3.  **Dreaming (Merging):** In a "dreaming" phase, the engine compares all clusters using a multi-threaded similarity algorithm. Similar clusters are merged into more abstract concepts.
4.  **Abstraction:** As clusters merge, they migrate to higher Brain Levels, representing increasingly complex linguistic patterns.

## 🚧 Current Project Status

* **Training:** Extremely fast on small-to-medium datasets. Multi-core scaling is implemented via OpenMP.
* **Persistence:** Full support for saving/loading the brain state via `.brainfile`.
* **Generation:** Currently in "Alpha". Generated text often reads like a *Wikipedia fever dream*—statistically relevant but lacking advanced grammatical cohesion. This is the main area of active development.

## 🧭 Vector based generation

`whai generate` uses the exact statistics and the vector space of the brain (trigram + document topic model + explanations per token). Design, hypotheses, measurements and the evaluation tools are described in [docs/vector-generation.md](docs/vector-generation.md).

    ./tools_fetch_corpus.sh && ./whai train-corpus corpus --stats-only
    ./whai generate "Isaac Newton" --seed 3 --length 40 --explain

Does dreaming help as a knowledge base? Benchmark, experiment and results: [docs/dreaming-retrieval.md](docs/dreaming-retrieval.md), [docs/dreaming-experiment.md](docs/dreaming-experiment.md).

## 🛠️ Installation & Build

### Prerequisites
* C++17 compatible compiler (GCC, Clang, or MSVC)
* [libcurl](https://curl.se/libcurl/)
* [OpenMP](https://www.openmp.org/)

### Compiling
Just type `make` in your command line. Works on Msys2 and linux.

## 🖥️ Usage

To train the brain (e.g., 15 random Wikipedia pages):

    ./whai crawl 15

To generate text from a seed word:

    ./whai generate "Apple"

## 🤝 Contributing

WhAI is an open-source experiment. If you are interested in "Low-Level AI", performance optimization, or statistical linguistics, your help is welcome!


---

* Disclaimer: WhAI is a research project and currently reflects the subjective opinions and experimental goals of its creator. *
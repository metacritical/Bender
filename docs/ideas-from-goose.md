# Ideas from Goose

Bender borrows several memory-layout ideas from **Goose**, an experimental
systems language by Wouter van Oortmerssen. This page explains what Bender
took from it and where each idea stands in Bender. The second half
summarises Goose itself as background. Goose is a separate language, not
part of Bender, and its numbers below are Goose's own published figures,
not Bender measurements.

*(This preface and the status table are AI-authored. The background
section below is the user's summary of Goose.)*

## What Bender took from Goose

| Idea | In Bender | Status |
| :--- | :--- | :--- |
| Pack small data inline instead of in separate heap blocks | Inline small arrays | Shipped |
| C-layout rows instead of hash tables | `defrecord` ([records](records.md)) | Shipped (steps 1-8 of 10) |
| Column-packed batches of rows | `defcolumns` | Measured; API approved, not built |
| Return unused arena pages to the OS | Arena page return | Shipped |
| Small, shrinkable stacks | Fiber stack windows and shrinking | Shipped |
| Prove index ranges once instead of per access | Whole-nest native regions | Partial |
| Remove short-lived objects entirely | Escape analysis | Planned |
| Write results straight into their destination | Destination passing | Planned |
| Scoped arenas, narrow index links, compact closure captures | — | Planned |

Bender keeps its garbage collector and dynamic semantics. It applies these
ideas where the compiler can prove them safe, and leaves programs unchanged
where it can't.

---

## Background: how Goose works

Systems programming languages traditionally rely on general-purpose heap allocators to manage dynamic data structures. While languages like C++ and Rust offer fine-grained memory control, dynamic per-node heap allocations introduce memory fragmentation, metadata overhead, and CPU cache invalidation penalties. **Goose 🪿** is an experimental systems programming language created by Wouter van Oortmerssen (author of Amiga E, Google FlatBuffers, and Lobster) that completely eliminates the general-purpose heap. By combining 64-bit virtual address space reservations with static data-stack assignment, Goose achieves execution speeds up to 3.54 times faster than idiomatic C++ while cutting peak memory consumption by up to 50%.

---

## 1. Architectural Philosophy and Development Methodology

Goose was conceived by Wouter van Oortmerssen to test whether a systems language could achieve superior cache locality and safety without relying on traditional heap managers (`malloc`/`free` or custom pointer-heavy arenas) or explicit lifetime syntax annotations. 

The initial language specification was published on August 27, followed by a fully functional parser on August 28, and native code generation by August 30. The compiler implementation was bootstrapped through an AI co-creation process using Anthropic's Claude. Van Oortmerssen provided the codebase of his Lobster compiler as a reference, had the AI extract a comprehensive style guide from it, and then directed the AI to build the Goose compiler pass by pass according to those strict engineering standards. This interactive design process forced explicit resolution of edge cases that traditional language specifications leave open.

---

## 2. In-Row Data Packing vs. Traditional Heap Layouts

The foundational innovation of Goose lies in its memory layout engine. Standard systems languages manage variable-length data (such as strings and vectors) by storing metadata on the stack or enclosing structure and placing the payload in separate heap blocks. Each heap allocation incurs an 8-byte pointer, length fields, capacity buffers, and allocator metadata.

### Memory Overhead Case Study: Customer Order Data Structure

Consider a standard customer order containing a customer name ("Alice"), a list of purchased items, quantities, and prices. The memory representation across C++, Rust, and Goose reveals stark differences in allocation efficiency:

| Implementation | Allocation Model | Memory Footprint | Memory Block Structure |
| :--- | :--- | :--- | :--- |
| **Idiomatic C++** | Heap Allocations (with Small String Optimization) | 160 Bytes | 1 contiguous block for items, inline SSO string structures for short names. |
| **Safe Rust** | Multi-Block Heap Allocations | 153 Bytes | 4 separate heap blocks (customer name, item list vector, and individual product code strings), each requiring an 8-byte pointer, length, and capacity headers. |
| **Goose 🪿** | Contiguous In-Row Data Packing | 29 Bytes | Single contiguous byte row with zero external heap allocations. |

### The Mechanics of 29-Byte Packing

In Goose, nested collections and strings are packed directly into a single contiguous byte row alongside the parent structure:

* **Text Payload (17 Bytes)**: Contains the raw character bytes for the customer name and product codes.
* **Length Attributes (4 Bytes)**: Compact integer encodings representing string and collection lengths.
* **Numeric Fields (8 Bytes)**: Directly embedded scalar values representing order identification numbers, item quantities, and unit prices.

Because data elements are stored inline without external pointer indirection, Goose eliminates pointer chasing and maximizes CPU L1/L2 cache line utility. Traversal through collections of variable-length items requires walking contiguous memory offsets or maintaining an index offset table, completely bypassing heap lookup costs.

---

## 3. The Goose Execution & Allocation Algorithm

Rather than requesting memory blocks from an operating system heap manager, Goose executes all dynamic data growth through isolated, high-capacity **Virtual Data Stacks**.

> **Virtual Address Space Layout Model**  
> Under a 64-bit operating system, each isolated Data Stack reserves a massive contiguous virtual address range (2 GB by default). The Base Pointer anchors the allocation, physical memory pages are committed by the kernel only as data is written, and a single Write Marker tracks the top of the stack for instantaneous bump allocations and $O(1)$ deallocations.

### Step-by-Step Allocation Pipeline

1. **Compile-Time Static Stack Assignment**: During compilation, the Goose compiler performs static lifetime analysis on all live growable variables. Any data structures with overlapping lifetimes that require dynamic growth are assigned to distinct virtual data stacks.
2. **Virtual Address Space Reservation**: At program initialization, the runtime reserves a massive virtual address region (typically 2 GB by default) for each allocated data stack. Under 64-bit operating systems, reserving virtual address space consumes zero physical RAM; memory pages are committed by the OS kernel only when physical writes occur.
3. **Top-of-Stack Bump Allocation**: Each data stack maintains a single write pointer marker. To append data or expand a list, the runtime writes directly at the marker position and advances the pointer forward. Goose enforces the **Single-Growth Rule**: every stack contains at most one active growable collection located at the top of the stack, ensuring that expanding a structure requires moving zero existing elements.
4. **Instant $O(1)$ Deallocation**: When a function or block scope owning a data stack finishes execution, releasing the entire dataset—regardless of whether it contains ten items or millions of nested elements—occurs via a single scalar instruction that resets the stack write marker back to its entry position.
5. **C Transpilation & Native Code Compilation**: The Goose compiler lowers high-level Goose source code through an ownership and stack assignment pass into clean C target code, which is then compiled into optimized native machine binaries using standard host compilers such as Clang or GCC.

---

## 4. Pointer Stability, Lifetime Safety, and Compiler Invariants

Traditional dynamic arrays (such as `std::vector` in C++) reallocate memory and copy elements to a larger heap block when capacity is exceeded, invalidating existing pointers and references. Safe Rust prevents this by disallowing mutable references while immutable references exist, forcing developers to use index offsets instead of direct pointers.

### The "Never-Move" Rule

Because Goose data stacks occupy vast contiguous virtual address space reservations, expanding a data structure never requires relocating existing data to a new memory block. This guarantees **Pointer Stability**:

* References to elements inside a growing list remain valid throughout their scope.
* Modifying an element via an early reference after the list has grown by millions of items executes safely and predictably without pointer invalidation.

### Compiler-Enforced Safety Guarantees

Goose enforces strict memory safety without requiring developers to write explicit lifetime annotations (such as Rust's `'a` syntax):

* **Ownership Tracking**: The compiler tracks the owning variable for every data reference. Programs fail to compile if a reference is detected outliving its owner.
* **Automated Bounds Checking**: Every list access is automatically bounds-checked at runtime, unless static compiler analysis proves the index is guaranteed to be within valid range.

---

## 5. Empirical Performance and Benchmark Evaluation

The Goose repository includes a suite of 16 benchmarks executed on a 64-bit Windows test environment using the Clang C compiler backend. All benchmark runs enforce strict execution criteria: results represent the best of three runs following two warm-up iterations, and every implementation variant is verified against an identical output checksum.

### Benchmark Speed Comparisons

Goose's performance was evaluated against three distinct baseline implementations:

| Comparison Baseline | Geometric Mean Speedup | Primary Performance Drivers |
| :--- | :--- | :--- |
| **Idiomatic C++** | **3.54x Faster** | Complete elimination of per-node heap allocations (`malloc`/`new`) and cache-friendly byte packing. |
| **Expert C++ (Arenas & Flat Layouts)** | **1.26x Faster** | Zero arena management overhead and native top-of-stack bump allocation. |
| **Safe Rust** | **1.19x Faster** | Direct pointer references eliminating index lookup overhead and stable address space layout. |

### Memory Footprint Reduction

* **vs. Idiomatic C++**: Peak memory usage is reduced by approximately **50%**.
* **vs. Safe Rust**: Peak memory usage is reduced by approximately **20%** (with real-world project ports demonstrating reductions from 17 MB in Rust down to 6 MB in Goose 🪿).

### Case Study: Binary Trees Allocation Test

The binary trees benchmark measures allocation speed under heavy object creation and destruction (building, traversing, and destroying deep node trees):

* **Idiomatic C++ (Per-Node Heap)**: 3.20 seconds
* **Safe Rust (Per-Node Heap)**: 3.10 seconds
* **Goose 🪿 (Virtual Stack Bump)**: **0.20 seconds** (~15.5x speedup over per-node heap implementations)
* **Expert C++ (Arena Control)**: ~0.40 seconds
* **Safe Rust (Arena Control)**: 0.24 seconds

When compared against custom arena-allocated baselines, Goose maintains a 15% speed advantage while providing compiler-enforced memory safety automatically.

### Industry Recognition and Validation

Goose's virtual stack allocation strategy attracted significant attention across the systems architecture community. Computer graphics pioneer John Carmack publicly noted that using multi-gigabyte virtual address ranges to make memory deallocations virtually free was an exciting architecture, highlighting that Goose's automated stack analysis elevates virtual stack allocation from a specialized manual technique into a general-purpose programming model. Following this recognition, Goose reached the front page of Hacker News, accumulating 604 points.

---

## 6. Architectural Trade-offs and Current Limitations

While Goose demonstrates compelling performance benefits, its architecture introduces specific design constraints:

1. **Virtual Address Space Saturation**: Reserving 2 GB virtual address spaces per stack relies heavily on 64-bit architectures. On 32-bit systems or environments with restricted virtual memory limits, the number of concurrent growable stacks is constrained.
2. **Recursion Constraints on Growing Data**: Because each virtual stack can hold only one actively growing structure at its top, recursive functions cannot maintain independently growing data structures across recursive call frames on the same stack.
3. **Sequential Traversal Requirement for Variable Layouts**: In-row packed items of varying byte lengths cannot be indexed via simple scalar multiplication (`base + i * size`). Accessing arbitrary elements requires sequential byte scanning or maintaining separate index pointer tables.
4. **Compiler Maturity**: As an experimental language, current compiler development focuses on core language primitives, transpiling to C target code for downstream compilation via Clang or GCC.

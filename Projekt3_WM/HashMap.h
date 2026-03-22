#pragma once

#include <cstddef>   
#include <new>       

// ============================================================
//  Szablony i struktury
// ============================================================

template <typename K>
struct DefaultHasher {
    std::size_t operator()(const K& key) const {
        // Ustalenie domyœlnych liczb dkla algorytmu FNV
        const unsigned char* p = reinterpret_cast<const unsigned char*>(&key);
        std::size_t h = 1469598103934665603ull; // domyœlna liczba FNV do XORa
        for (std::size_t i = 0; i < sizeof(K); ++i) {
            h ^= static_cast<std::size_t>(p[i]);
            h *= 1099511628211ull; // mno¿ik FNV
        }
        return h;
    }
};

template <>
struct DefaultHasher<int> {
    std::size_t operator()(const int& key) const {
        // mieszanie liczb w prypadku INTów. Dla wiêkszej losowoœci Bucketów
        std::size_t x = static_cast<std::size_t>(key);
        x ^= (x >> 16);
        x *= 0x7feb352d;
        x ^= (x >> 15);
        x *= 0x846ca68b;
        x ^= (x >> 16);
        return x;
    }
};

template <>
struct DefaultHasher<const char*> {
    std::size_t operator()(const char* const& s) const {
        // FNV-1a dla C-stringa
        std::size_t h = 1469598103934665603ull;
        if (!s) return h;
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p; ++p) {
            h ^= static_cast<std::size_t>(*p);
            h *= 1099511628211ull;
        }
        return h;
    }
};

// Porównywanie kluczy
template <typename K>
struct DefaultKeyEqual {
    bool operator()(const K& a, const K& b) const {
        return a == b;
    }
};

// Sprawdzenie wartoœci klucza
template <>
struct DefaultKeyEqual<const char*> {
    bool operator()(const char* const& a, const char* const& b) const {
        if (a == b) return true;
        if (!a || !b) return false;

        const char* pa = a;
        const char* pb = b;

        while (*pa && *pb) {
            if (*pa != *pb) return false;
            ++pa;
            ++pb;
        }
        return *pa == *pb; // oba musz¹ skoñczyæ w tym samym momencie
    }
};

// ============================================================
//  HashMapa i operator listy do Bucketów
// ============================================================

template <typename Key,
    typename Value,
    typename Hasher = DefaultHasher<Key>,
    typename KeyEqual = DefaultKeyEqual<Key> >
class HashMap {
private:
    // Tworzenie Node z kluczem, wartoœci¹ oraz wskaŸnikiem
    struct Node {
        Key   key;
        Value value;
        Node* next;

        Node(const Key& k, const Value& v, Node* n)
            : key(k), value(v), next(n) {}
    };

public:
    // Widok elementu dla iteratora (zamiast std::pair)
    struct EntryRef {
        const Key& key;
        Value& value;
    };

    class Iterator {
    public:
        Iterator() : map_(nullptr), bucket_(0), node_(nullptr) {}

        EntryRef operator*() const {
            
            return EntryRef{ node_->key, node_->value };
        }

        Iterator& operator++() {
            if (!map_ || !node_) return *this;

            // Najpierw kolejny w liœcie w tym samym kube³ku
            if (node_->next) {
                node_ = node_->next;
                return *this;
            }

            // szukanie niepustych bucketów
            std::size_t b = bucket_ + 1;
            while (b < map_->bucket_count_) {
                if (map_->buckets_[b]) {
                    bucket_ = b;
                    node_ = map_->buckets_[b];
                    return *this;
                }
                ++b;
            }

            // Koniec
            bucket_ = map_->bucket_count_;
            node_ = nullptr;
            return *this;
        }

        // Sprawdzenie mapy, bucketa i wez³a
        bool operator==(const Iterator& other) const {
            return map_ == other.map_ && bucket_ == other.bucket_ && node_ == other.node_;
        }

        bool operator!=(const Iterator& other) const {
            return !(*this == other);
        }

    private:
        friend class HashMap;

        Iterator(HashMap* m, std::size_t b, Node* n)
            : map_(m), bucket_(b), node_(n) {}

        HashMap* map_;
        std::size_t bucket_;
        Node* node_;
    };

public:
    HashMap()
        : buckets_(nullptr),
        bucket_count_(0),
        size_(0),
        max_load_factor_(0.75f) { //maksymalny wspó³czynnik bucketów do elementów
        init_buckets_(8); // domyœlna liczba bucketów
    }

    // Wymuszenie jawnego wywo³ania konstruktora
    explicit HashMap(std::size_t initial_buckets)
        : buckets_(nullptr),
        bucket_count_(0),
        size_(0),
        max_load_factor_(0.75f) {
        if (initial_buckets < 2) initial_buckets = 2;
        // zaokr¹glenie do potêgi 2
        init_buckets_(round_up_pow2_(initial_buckets));
    }

    // Destruktor HashMapy
    ~HashMap() {
        clear();
        delete[] buckets_;
        buckets_ = nullptr;
        bucket_count_ = 0;
    }

    // Zabezpieczenie przed p³ytkim kopiowaniem
    HashMap(const HashMap&) = delete;
    HashMap& operator=(const HashMap&) = delete;

    // ------------------------------------------------------------
    // Podstawowe API
    // ------------------------------------------------------------

    // Iloœæ elementów w mapie
    std::size_t size() const { return size_; }

    // Sprawdzanie czy mapa jest pusta
    bool empty() const { return size_ == 0; }

    // Usuwanie wszystkich Node'ów z Bucketów
    void clear() {
        if (!buckets_) return;
        for (std::size_t i = 0; i < bucket_count_; ++i) {
            Node* n = buckets_[i];
            while (n) {
                Node* next = n->next;
                delete n;
                n = next;
            }
            buckets_[i] = nullptr;
        }
        size_ = 0;
    }

    // funkcja insert(), która nadpisuje albo tworzy i dodaje wartoœci
    bool insert(const Key& key, const Value& value) {
        maybe_rehash_();

        const std::size_t idx = bucket_index_(key);
        Node* n = buckets_[idx];
        while (n) {
            if (key_equal_(n->key, key)) {
                n->value = value;
                return false; 
            }
            n = n->next;
        }

        Node* created = new (std::nothrow) Node(key, value, buckets_[idx]);
        if (!created) {
            return false;
        }

        buckets_[idx] = created;
        ++size_;
        return true;
    }

    // operator[]: jeœli brak -> dodaje z Value() i zwraca referencjê
    Value& operator[](const Key& key) {
        // Sprawdzenie wspó³czynnika zape³nienia Bucketów
        maybe_rehash_();

        const std::size_t idx = bucket_index_ (key);
        Node* n = buckets_[idx];
        while (n) {
            if (key_equal_(n->key, key)) {
                return n->value;
            }
            n = n->next;
        }

        // Nie znaleziono: wstaw domyœln¹ wartoœæ
        Node* created = new (std::nothrow) Node(key, Value(), buckets_[idx]);
        if (!created) {
            static Value dummy{};
            return dummy;
        }

        buckets_[idx] = created;
        ++size_;
        return created->value;
    }

    // Zwraca wskaŸnik na wartoœæ albo nullptr
    Value* find(const Key& key) {
        // Oblicza nr bucketa
        const std::size_t idx = bucket_index_(key);
        Node* n = buckets_[idx];
        // Przeszukiwanie listy w Bucket'cie
        while (n) {
            // Sprawdzanie klucza
            if (key_equal_(n->key, key)) return &n->value;
            n = n->next;
        }
        return nullptr;
    }

    // Szukanie klucza
    const Value* find(const Key& key) const {
        // Oblicza nr bucketa
        const std::size_t idx = bucket_index_(key);
        Node* n = buckets_[idx];
        while (n) {
            if (key_equal_(n->key, key)) return &n->value;
            n = n->next;
        }
        return nullptr;
    }

    // ------------------------------------------------------------
    // Iteratory
    // ------------------------------------------------------------

    //Przeszukiwanie listy w bucket'cie
    Iterator begin() {
        if (!buckets_ || bucket_count_ == 0) return end();
        for (std::size_t i = 0; i < bucket_count_; ++i) {
            if (buckets_[i]) return Iterator(this, i, buckets_[i]);
        }
        return end();
    }

    //Znalezienie danego elemenetu
    Iterator end() {
        return Iterator(this, bucket_count_, nullptr);
    }

private:
    // ------------------------------------------------------------
    // Hashowanie i buckety
    // ------------------------------------------------------------

    //mno¿enie za pomoc¹ AND klucza i liczby bucketów -1. Wynik daje nr kube³ka
    std::size_t bucket_index_(const Key& key) const {
        return hasher_(key) & (bucket_count_ - 1);
    }

    //inicjalizacja bucketów i czyszczenie pamiêci
    void init_buckets_(std::size_t count_pow2) {
        bucket_count_ = (count_pow2 < 2) ? 2 : count_pow2;

        buckets_ = new (std::nothrow) Node * [bucket_count_];
        if (!buckets_) {
            bucket_count_ = 0;
            return;
        }
        for (std::size_t i = 0; i < bucket_count_; ++i) buckets_[i] = nullptr;
    }

    //zaokr¹glanie liczby bucketów do potêgi 2
    static std::size_t round_up_pow2_(std::size_t x) {
        std::size_t p = 1;
        while (p < x) p <<= 1;
        return p;
    }

    //wspó³czynnik bucketów do elementów
    float load_factor_() const {
        if (bucket_count_ == 0) return 0.0f;
        return static_cast<float>(size_) / static_cast<float>(bucket_count_);
    }

    //porównanie wspó³czynnika (max 0.75)
    void maybe_rehash_() {
        if (bucket_count_ == 0) return;
        if (load_factor_() > max_load_factor_) {
            rehash_(bucket_count_ * 2);
        }
    }

    //Stworzenie nowych bucketów (2 razy wiêcej)
    void rehash_(std::size_t new_bucket_count_pow2) {
        new_bucket_count_pow2 = round_up_pow2_(new_bucket_count_pow2);
        Node** new_buckets = new (std::nothrow) Node * [new_bucket_count_pow2];
        if (!new_buckets) return;

        for (std::size_t i = 0; i < new_bucket_count_pow2; ++i) new_buckets[i] = nullptr;

        // Przepoisanie Node'ów do nowej tablicy kube³ków
        for (std::size_t i = 0; i < bucket_count_; ++i) {
            Node* n = buckets_[i];
            while (n) {
                Node* next = n->next;

                const std::size_t new_idx = hasher_(n->key) & (new_bucket_count_pow2 - 1);
                n->next = new_buckets[new_idx];
                new_buckets[new_idx] = n;

                n = next;
            }
            buckets_[i] = nullptr;
        }

        delete[] buckets_;
        buckets_ = new_buckets;
        bucket_count_ = new_bucket_count_pow2;
    }

private:
    Node** buckets_;
    std::size_t bucket_count_;
    std::size_t size_;
    float       max_load_factor_;

    Hasher   hasher_;
    KeyEqual key_equal_;
};


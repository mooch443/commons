#ifndef VIDEO_TYPES_H
#define VIDEO_TYPES_H

#ifndef COMMONS_IS_SHARED_LIBRARY
    #define COMMONS_IS_SHARED_LIBRARY 0
#endif

#if !defined(_WIN32) && !defined(WIN32)
    #if __cplusplus <= 199711L
      #error This library needs at least a C++11 compliant compiler
    #endif

    #if defined(COMMONS_EXPORTS)
        #define COMMONS_EXPORT __attribute__((visibility("default")))
    #else
        #define COMMONS_EXPORT
    #endif

    #if defined(__APPLE__) && defined(__clang__)
        #define COMMONS_TYPE_EXPORT __attribute__((visibility("default"), type_visibility("default")))
    #else
        #define COMMONS_TYPE_EXPORT COMMONS_EXPORT
    #endif

    #define EXPIMP_TEMPLATE

#else
    #if defined(COMMONS_EXPORTS)
        #define COMMONS_EXPORT __declspec(dllexport)
    #elif !COMMONS_IS_SHARED_LIBRARY
        #define COMMONS_EXPORT
    #else
        #define COMMONS_EXPORT __declspec(dllimport)
    #endif

    #define COMMONS_TYPE_EXPORT COMMONS_EXPORT

    #define EXPIMP_TEMPLATE
#endif

namespace cmn {
consteval bool commons_is_shared_library() {
#if COMMONS_IS_SHARED_LIBRARY
    return true;
#else
    return false;
#endif
}
}


#include <misc/metastring.h>
#include <misc/utilsexception.h>
#include <misc/format.h>
#include <misc/checked_casts.h>
#include <misc/EnumClass.h>
#include <misc/custom_exceptions.h>
#include <new>
#include <utility>
#include <misc/IllegalVector.h>

namespace cmn {
template <typename T>
class NoInitializeAllocator : public std::allocator< T > {
public:
    template <typename U>
    struct rebind {
        typedef NoInitializeAllocator<U> other;
    };
    
    //provide the required no-throw constructors / destructors:
    NoInitializeAllocator() throw() : std::allocator<T>() { };
    NoInitializeAllocator(const NoInitializeAllocator<T>& rhs) throw() : std::allocator<T>(rhs) { };
    ~NoInitializeAllocator() throw() { };
    
    //import the required typedefs:
    typedef T& reference;
    typedef const T& const_reference;
    typedef T* pointer;
    typedef const T* const_pointer;
    
    
    using std::allocator<T>::allocator;

    // Allow normal constructions (copy, move, etc.)
    template <typename U, typename... Args>
    void construct(U* p, Args&&... args) {
        ::new (static_cast<void*>(p)) U(std::forward<Args>(args)...);
    }

    // Suppress default initialization for T
    void construct(T*) noexcept {
        // no-op: leave uninitialized
    }
};
template <class T, class U>
bool operator==(const NoInitializeAllocator<T>&, const NoInitializeAllocator<U>&) { return true; }
template <class T, class U>
bool operator!=(const NoInitializeAllocator<T>&, const NoInitializeAllocator<U>&) { return false; }

using PixelArray_t = IllegalArray<uchar>;
}

#include <misc/detail.h>
#include <misc/vec2.h>

#ifdef _MSC_VER
#include <intrin.h>

DWORD __inline __builtin_ctz32(uint32_t value)
{
    DWORD trailing_zero = 0;
    _BitScanForward(&trailing_zero, value);
    return trailing_zero;
}
#else
inline int __builtin_ctz32(uint32_t value) {
    return __builtin_ctz(value);
}
#endif

namespace cmn::file {
/// RAII wrapper around a C ``FILE*``.
///
/// IMPORTANT: every operation that touches the underlying ``FILE*`` (closing,
/// writing, reading) is implemented out-of-line in ``types.cpp`` and therefore
/// always runs inside ``commons``' C runtime -- the same one that ``Path::fopen``
/// used to create the handle. This is required by all-custom Windows builds,
/// which use the static CRT (``/MT``) and therefore give each binary a private
/// runtime. Environment-provider builds use ``/MD``, but retaining one owner for
/// the handle remains the safe ABI boundary. Keep all I/O behind these methods;
/// never call ``fwrite``/``fclose`` on ``get()`` outside of ``commons``.
class FilePtr {
public:
    FilePtr() : file_(nullptr) {}

    explicit FilePtr(FILE* file)
        : file_(file)
    {}

    ~FilePtr();

    FilePtr(const FilePtr&) = delete;
    FilePtr& operator=(const FilePtr&) = delete;

    FilePtr(FilePtr&& other) noexcept : file_(other.file_) {
        other.file_ = nullptr;
    }

    FilePtr& operator=(FilePtr&& other) noexcept;

    explicit operator bool() const {
        return file_ != nullptr;
    }

    bool operator==(const FilePtr& other) const {
        return file_ == other.file_;
    }

    bool operator!=(const FilePtr& other) const {
        return !(*this == other);
    }

    bool operator==(std::nullptr_t) const {
        return file_ == nullptr;
    }

    bool operator!=(std::nullptr_t) const {
        return file_ != nullptr;
    }

    // Reset the FilePtr to a new value (closes the current handle, if any).
    void reset(FILE* newFile = nullptr);

    // Assignment operator for nullptr
    FilePtr& operator=(std::nullptr_t) {
        reset();
        return *this;
    }

    /// Write ``bytes`` bytes from ``data``; returns the number of bytes written.
    /// Must be used instead of ``fwrite(.., get())`` from outside ``commons``.
    size_t write(const void* data, size_t bytes);

    /// Read up to ``bytes`` bytes into ``data``; returns the number of bytes read.
    size_t read(void* data, size_t bytes);

    FILE* get() const {
        return file_;
    }

private:
    FILE* file_;
};
}


/**
 * ======================
 * THREAD-SAFE methods
 * ======================
 */

namespace cmn {
namespace blob {
using lines_t = std::vector<HorizontalLine>;
using line_ptr_t = std::unique_ptr<lines_t>;
using pixel_ptr_t = std::unique_ptr<PixelArray_t>;

//using ObjectClass_t = std::map<uint16_t, std::string>;
class ObjectClass_t : public std::map<uint16_t, std::string> {
public:
    using std::map<uint16_t, std::string>::map;
    std::string toStr() const;
    static consteval std::string_view class_name() { return "map<uint16,string>"; }
    
    static ObjectClass_t fromStr(cmn::StringLike auto&& str) {
        std::string_view sv = utils::string_like_view(std::forward<decltype(str)>(str));
        
        ObjectClass_t result;
        auto parts = util::parse_array_parts(util::truncate(sv));
        util::enforce_no_empty_elements(parts, ObjectClass_t::class_name());
        
        std::vector<std::string> collected_array_values;
        std::optional<uint16_t> max_element;
        for(auto &part : parts) {
            auto map_parts = util::parse_array_parts<':'>(part);
            if(map_parts.size() == 2u) {
                /// we were given a map
                auto key_str = Meta::fromStr<std::string>(map_parts.front());
                auto value_str = Meta::fromStr<std::string>(map_parts.back());
                uint16_t index = Meta::fromStr<uint16_t>(key_str);
                if(not max_element
                   || index > *max_element)
                {
                    max_element = index;
                }
                result[index] = std::move(value_str);
            } else {
                /// its just an array i guess
                collected_array_values.push_back(std::string(part));
            }
        }
        if(not collected_array_values.empty()) {
            if(not max_element)
                max_element = 0u;
            else
                max_element = *max_element + 1u;
            
            for(size_t i = 0; i < collected_array_values.size(); ++i) {
                result[i + *max_element] = Meta::fromStr<std::string>(collected_array_values[i]);
            }
        }
        return result;
    }
    glz::generic to_json() const;
};
using MaybeObjectClass_t = std::optional<ObjectClass_t>;

enum class Focus {
    Center,
    Left,
    Right
};

// Linear Weighting
template<Focus Dir>
struct LinearTemporalWeighting {
    static float calculate_weight(size_t current_index, size_t array_length) {
        float center = (Dir == Focus::Center) ? array_length / 2.0f :
                       (Dir == Focus::Left)  ? 0.0f :
                       array_length;
        return 1.0f - std::abs(center - static_cast<float>(current_index)) / array_length;
    }
};

// Exponential Weighting
template<Focus Dir>
struct ExponentialTemporalWeighting {
    static float calculate_weight(size_t current_index, size_t array_length) {
        float center = (Dir == Focus::Center) ? array_length / 2.0f :
                       (Dir == Focus::Left)  ? 0.0f :
                       array_length;
        return std::exp(-std::abs(center - static_cast<float>(current_index)) / array_length);
    }
};

// Gaussian Weighting
template<Focus Dir>
struct GaussianTemporalWeighting {
    static float calculate_weight(size_t current_index, size_t array_length) {
        float center = (Dir == Focus::Center) ? array_length / 2.0f :
                       (Dir == Focus::Left)  ? 0.0f :
                       array_length;
        float sigma = array_length / 6.0f;
        float diff = center - static_cast<float>(current_index);
        return std::exp(-0.5f * diff * diff / (sigma * sigma));
    }
};

struct Pose {
    struct Point {
        /// x now encodes visibility. if it is visible normmally, the top bit
        /// will be zero. for invisible it will be 1.
        uint16_t _x{0}, _y{0};
        
        constexpr Point(const cmn::Vec2& v, bool visible = true)
            : _x(cmn::narrow_cast<uint16_t>(v.x)),
              _y(cmn::narrow_cast<uint16_t>(v.y))
        {
            assert(v.x >= 0 && v.y >= 0);
            if(not visible) {
                _x |= 1 << 15;
            }
        }
        constexpr Point(uint16_t x, uint16_t y, bool visible) noexcept
            : _x(x | (visible ? 0 : 1) << 15),
              _y(y)
        {}
        
        static constexpr Point from_raw(uint16_t x, uint16_t y) noexcept {
            Point p;
            p._x = x;
            p._y = y;
            return p;
        }
        
        constexpr Point() noexcept = default;
        constexpr Point(const Point&) noexcept = default;
        constexpr Point& operator= (const Point&) noexcept = default;
        constexpr Point& operator= (Point&&) noexcept = default;

        constexpr bool operator==(const Point&) const noexcept = default;
        constexpr bool operator!=(const Point&) const noexcept = default;
        constexpr auto operator<=>(const Point&) const = default;
        
        constexpr Point& operator=(const Vec2& v) noexcept {
            move_to(v);
            return *this;
        }
        
        constexpr bool valid() const noexcept {
            return x() > 0 || y() > 0;
        }
        constexpr bool visible() const noexcept {
            return ((_x >> 15) & 0x1) == 0;
        }
        constexpr void set_visible(bool visible) noexcept {
            _x = (_x & 0x7FFF) | ((visible ? 0 : 1) << 15);
        }
        
        constexpr uint16_t x() const noexcept {
            return _x & 0x7FFF;
        }
        constexpr uint16_t y() const noexcept {
            return _y;
        }

        constexpr operator Vec2() const noexcept {
            return Vec2(x(), y());
        }
        
        constexpr void move_to(Vec2 target) {
            assert(target.x >= 0 && target.x <= 0x7FFF);
            assert(target.y >= 0 && target.y <= 0xFFFF);
            _x = cmn::narrow_cast<uint16_t>(target.x) | (_x & 0x8000);
            _y = cmn::narrow_cast<uint16_t>(target.y);
        }
        
        static Point fromStr(cmn::StringLike auto&& str) {
            auto sv = utils::string_like_view(std::forward<decltype(str)>(str));
            auto parts = util::parse_array_parts(util::truncate(sv));
            
            if(parts.size() == 2) {
                return Point{
                    cmn::narrow_cast<uint16_t>(Meta::fromStr<Float2_t>(parts.front())),
                    cmn::narrow_cast<uint16_t>(Meta::fromStr<Float2_t>(parts.back())),
                    true
                };
            } else if(parts.size() == 3) {
                return Point{
                    cmn::narrow_cast<uint16_t>(Meta::fromStr<Float2_t>(parts.at(0))),
                    cmn::narrow_cast<uint16_t>(Meta::fromStr<Float2_t>(parts.at(1))),
                    Meta::fromStr<uint8_t>(parts.at(2)) ? true : false
                };
            }
            
            throw InvalidArgumentException("Invalid format for Pose::Point: ", sv);
            //return Point(cmn::Meta::fromStr<Vec2>(std::forward<decltype(str)>(str)));
        }
        static consteval std::string_view class_name() {
            return "Pose::Point";
        }
        std::string toStr() const {
            if(not visible()) {
                return "["+cmn::Meta::toStr(x())+","+cmn::Meta::toStr(y())+",0]";
            }
            return "["+cmn::Meta::toStr(x())+","+cmn::Meta::toStr(y())+",1]";
        }
        glz::generic to_json() const {
            // output as [x, y, visibility]
            if(not visible())
                return {x(), y(), uint8_t(0)};
            return {x(), y(), uint8_t(1)};
        }
        
        constexpr static Point invalid() noexcept { return Point{}; }
    };
    
    struct Bone {
        Point A, B;
        Bone(const std::vector<Point>& points, size_t index)
            :  A(points.at(index)), B(points.at(index + 1 >= points.size() ? 0u : (index + 1)))
        { }
        
        [[nodiscard]] float length() const noexcept { return euclidean_distance(A, B); }
    };

    struct Skeleton {
    public:
        struct Connection {
            uint8_t from{0}, to{0};
            std::string name;
            std::string toStr() const;

            auto operator<=>(const Connection&) const = default;
            constexpr bool operator==(const Connection& other) const noexcept = default;
            constexpr bool operator!=(const Connection& other) const noexcept = default;

            static consteval std::string_view class_name() noexcept { return "Connection"; }
            static Connection fromStr(std::string_view);
            glz::generic to_json() const;
        };
        
    protected:
        static std::mutex _mutex;
        static std::unordered_map<std::string, Skeleton> _registered;
        
        GETTER(std::vector<Connection>, connections);
        
    public:
        Skeleton() = default;
        Skeleton(std::vector<Connection>&& connections)
            : _connections(std::move(connections))
        {}

        std::strong_ordering operator<=>(const Skeleton& other) const {
            // first compare the name, then the connections (manually)
            //auto cmp = _name <=> other._name;
            //if(cmp != 0)
            //    return cmp;
            for(size_t i = 0; i < _connections.size(); ++i) {
                auto cmp = _connections[i] <=> other._connections[i];
                if(cmp != 0)
                    return cmp;
            }
            return std::strong_ordering::equivalent;
        }
        bool operator==(const Skeleton& other) const noexcept = default;
        bool operator!=(const Skeleton& other) const noexcept = default;

        static Skeleton fromStr(cmn::StringLike auto && str) {
            std::vector<blob::Pose::Skeleton::Connection> array;
            
            try {
                array = Meta::fromStr<std::vector<blob::Pose::Skeleton::Connection>>(std::forward<decltype(str)>(str));
                
            } catch(...) {
                auto outer = util::parse_array_parts(util::truncate(utils::string_like_view(str)));
                if(outer.size() < 2)
                    throw InvalidArgumentException("Invalid skeleton string: ", str);
                array = Meta::fromStr<std::vector<blob::Pose::Skeleton::Connection>>(outer.at(1));
            }
            
            return Skeleton(std::move(array));
        }
        std::set<uint8_t> keypoint_indexes() const;
        bool empty() const;
        std::string toStr() const;
        glz::generic to_json() const;
        static consteval std::string_view class_name() noexcept { return "Skeleton"; }
        //static void add(Skeleton&&);
        static Skeleton get(const std::string&);
        static bool exists(const std::string& name);
    };
    
    struct Skeletons {
        std::map<std::string, Skeleton> _skeletons;
        
        std::optional<Skeleton> get(const std::string& name) const;
        
        std::string toStr() const;
        glz::generic to_json() const;
        static consteval std::string_view class_name() noexcept { return "Skeletons"; }
        static Skeletons fromStr(cmn::StringLike auto&& str) {
            try {
                return Skeletons{
                    ._skeletons = Meta::fromStr<std::map<std::string, Skeleton>>(str)
                };
                
            } catch(...) {
                /// support old format too
                try {
                    return Skeletons{
                        ._skeletons = {{"", Meta::fromStr<Skeleton>(str) }}
                    };
                    
                } catch(...) { }
                
                throw;
            }
        }
        
        std::strong_ordering operator<=>(const Skeletons& other) const {
            // first compare the name, then the connections (manually)
            //auto cmp = _name <=> other._name;
            //if(cmp != 0)
            //    return cmp;
            return _skeletons <=> other._skeletons;
        }
        bool operator==(const Skeletons& other) const noexcept = default;
        bool operator!=(const Skeletons& other) const noexcept = default;
    };
    
    //! coordinates of the bones
    std::vector<Point> points;
    
    [[nodiscard]] Bone bone(size_t index) const {
        if(index >= points.size())
            throw std::out_of_range("Index "+cmn::Meta::toStr(index)+" out of range for Pose with "+cmn::Meta::toStr(size())+" points.");
        return Bone(points, index);
    }
    
    [[nodiscard]] const Point& point(size_t index) const {
        return points.at(index);
    }
    
    [[nodiscard]] Size2 dimensions() const noexcept;
    
    [[nodiscard]] size_t size() const noexcept { return points.size(); }
    [[nodiscard]] bool empty() const noexcept { return points.empty(); }

    template<typename WeightPolicy, typename T>
        requires requires (T t) { { t(std::size_t{}) } -> std::convertible_to<const Pose&>; }
    static auto mean(T&& values, std::size_t num, const std::vector<size_t>& ignore_indexes = {}) {
        if(num == 0) {
            throw std::out_of_range("Number of poses must be greater than zero.");
        }

        std::vector<Vec2> relativePoints(values(0).points.size());
        std::vector<float> weights(relativePoints.size(), 0.0f);

        Vec2 referencePointSum(0, 0);
        float referenceWeightSum = 0.0f;

        for(size_t i = 0; i < num; ++i) {
            const Pose& pose = values(i);
            if(pose.empty())
                continue;
            
            double samples = 0;
            Vec2 referencePoint;// = pose.points[referenceJointIndex];
            for(auto &pt : pose.points) {
                if(pt.valid()
                   && pt.visible())
                {
                    referencePoint += Vec2(pt);
                    samples++;
                }
            }
            if(samples > 0)
                referencePoint /= samples;
            else
                continue;
            
            float weight = WeightPolicy::calculate_weight(i, num);

            for(size_t j = 0; j < pose.points.size(); ++j) {
                if(pose.points[j].valid()
                   && pose.points[j].visible())
                {
                    Vec2 relativePos = Vec2(pose.points[j]) - referencePoint;
                    relativePoints[j] += relativePos * weight;
                    weights[j] += weight;
                }
            }

            referencePointSum += referencePoint * weight;
            referenceWeightSum += weight;
        }

        if(referenceWeightSum == 0.0f) {
            return Pose{};
            //throw std::runtime_error("Reference weight sum cannot be zero.");
        }

        Vec2 averageReferencePoint = referencePointSum / referenceWeightSum;
        
        Pose pose;
        pose.points.resize(relativePoints.size());

        for(size_t i = 0; i < relativePoints.size(); ++i) {
            if(weights[i] == 0.0f || contains(ignore_indexes, i)) {
                pose.points[i] = Point::invalid();
            } else {
                Vec2 meanRelativePos = relativePoints[i] / weights[i];
                pose.points[i] = Point((averageReferencePoint + meanRelativePos).clip(0), true);
            }
        }
        
        return pose;
    }

    std::string toStr() const;
    static consteval std::string_view class_name() { return "Pose"; }
    static Pose fromStr(const std::string&);

    constexpr bool operator==(const Pose& other) const noexcept {
        return points == other.points;
    }
    glz::generic to_json() const;
};

template<std::ranges::range T>
Size2 dimensions_of(const T& points) noexcept {
    Bounds bds(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
    for(auto &pt : points) {
        if constexpr(requires (decltype(pt) p) {
            { p.valid() } -> std::convertible_to<bool>;
        }) {
            if(not pt.valid())
                continue;
        }
        if constexpr(requires (decltype(pt) p) {
            { p.visible() } -> std::convertible_to<bool>;
        }) {
            if(not pt.visible())
                continue;
        }
        
        Float2_t x, y;
        if constexpr(requires (decltype(pt) p) {
            { p.x() } -> std::convertible_to<Float2_t>;
        }) {
            x = pt.x();
            y = pt.y();
        } else {
            x = pt.x;
            y = pt.y;
        }
        
        if(x < bds.x)      bds.x = x;
        if(y < bds.y)      bds.y = y;
        if(x > bds.width)  bds.width = x;
        if(y > bds.height) bds.height = y;
    }
    if(bds.x == FLT_MAX || bds.y == FLT_MAX)
        return Size2();
    return bds.size() - bds.pos();
}

struct SegmentedOutlines {
    struct Outline {
        std::vector<int32_t> _points; // has to be divisible by 2 (x,y)
        //bool valid() const { return not _points.empty(); }
        size_t size() const {
            return _points.size() / 2u; // assume divisible by 2
        }
        Vec2 operator[](size_t index) const {
            return Vec2(_points[index * 2u], _points[index * 2u + 1]);
        }
        operator std::vector<Vec2>() const {
            const size_t N = size();
            std::vector<Vec2> pts;
            pts.resize(N);
            for(size_t index = 0; index < N; ++index)
                pts[index] = (*this)[index];
            return pts;
        }
        
        static Outline from_vectors(const std::vector<Vec2>& pts) {
            Outline outline;
            outline._points.resize(pts.size() * 2);
            for(size_t i=0, N = pts.size(); i<N; ++i) {
                auto& pt = pts[i];
                outline._points[i * 2u] = (int32_t(pt.x));
                outline._points[i * 2u + 1] = (int32_t(pt.y));
            }
            return outline;
        }
        
        constexpr bool operator==(const Outline&) const noexcept = default;
    };
    
    std::optional<Outline> original_outline;
    std::vector<Outline> lines;
    
    bool has_original_outline() const { return original_outline.has_value(); }
    bool has_holes() const { return not lines.empty(); }
    
    void add(Outline&& outline) {
        lines.emplace_back(std::move(outline));
    }
    
    void set_original(const std::vector<Vec2>& pts) {
        if(original_outline.has_value())
            throw std::runtime_error("Outline is already set.");
        original_outline = Outline::from_vectors(pts);
    }
    
    void add(const std::vector<Vec2>& pts) {
        lines.emplace_back(Outline::from_vectors(pts));
    }
    
    constexpr bool operator==(const SegmentedOutlines&) const noexcept = default;
};

struct Prediction {
    uint8_t clid{255u}; // up to 254 classes
    uint8_t p{0u}; // [0,255] -> [0,1]
    blob::Pose pose{};
    blob::SegmentedOutlines outlines{};
    
    bool valid() const { return clid < 255u; }
    std::string toStr() const;
    static consteval std::string_view class_name() { return "Prediction"; }
    constexpr float probability() const { return float(p) / 255.f; }
    
    constexpr bool operator==(const Prediction&) const noexcept = default;
};

struct Pair {
    blob::line_ptr_t lines;
    blob::pixel_ptr_t pixels;
    uint8_t extra_flags;
    Prediction pred;
    
    Pair() = default;
    Pair(Pair&&) = default;
    Pair(line_ptr_t&& lines, pixel_ptr_t&& pixels, uint8_t extra_flags = 0, Prediction&& pred = {});
    Pair& operator=(Pair&&) = default;
};
}

typedef std::vector<blob::Pair> blobs_t;
constexpr int CV_MAX_THICKNESS = 32767;
}


#define DEBUG_CV(COMMAND) try { COMMAND; } catch(const cv::Exception& e) { FormatExcept("OpenCV Exception ('", __FILE__ ,"':", __LINE__ ,"): ", #COMMAND ,"\n", e.what()); }

namespace cmn::tf {
    void imshow(const std::string& name, const cv::Mat& mat, std::string label = "");
    void imshow(const std::string& name, const gpuMat& mat, std::string label = "");
    void destroyAllWindows();
    void show();
    void waitKey(std::string name);
}

namespace track {
    
}

#endif

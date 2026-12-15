#ifndef SU_SIMPLE_GRAPH_HPP
#define SU_SIMPLE_GRAPH_HPP

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace su
{
// 这两个结构用于从链表导入数据。调用方负责管理链表，最后一个节点的 next_node 应为空。
// insert_vertex(vertex) 会复制编号和权重，返回后调用方就可以释放或修改原链表。
struct EdgeNode
{
    EdgeNode* next_node = nullptr; // 同一起点的下一条出边
    int data = 0;                  // 这条边的终点编号
    unsigned int weight = 1;       // 边权，允许为 0
};
typedef EdgeNode EDGE_NODE_TYPE;

struct Vertex
{
    EdgeNode* next_node = nullptr; // 该顶点的第一条出边，为空表示没有出边
    int data = 0;                  // 顶点自身的编号，也是出边的起点编号

    // 顶点身份由编号确定，比较时忽略出边链表。
    bool operator<(const Vertex& other) const { return data < other.data; }
    bool operator==(const Vertex& other) const { return data == other.data; }
};
typedef Vertex VERTEX_TYPE;

// 用邻接表存储有向图。1 -> 2 和 2 -> 1 是两条独立的边，允许 1 -> 1 这样的自环。
// 同一起点到同一终点最多保留一条边。复制 Graph 后，两张图可以独立修改和销毁。
//
// 例如依次调用
//     Graph g;
//     g.insert_edge(1, 2, 10);
//     g.insert_edge(1, 3, 20);
//     g.insert_edge(2, 3, 30);
//     g.insert_vertex(4);
//
// vertices_ 中有 4 个顶点，edge_count_ 为 3。每个括号内依次是终点编号和权重。
//     key        value
//      1    ->   [(2, 10), (3, 20)]
//      2    ->   [(3, 30)]
//      3    ->   []                    有入边，没有出边
//      4    ->   []                    孤立顶点，没有入边和出边
//
// 下文用 V 表示顶点总数，E 表示边总数，d 表示指定起点的出边数。
// 复杂度按哈希表平均查找 O(1) 计算，整张图的存储空间为 O(V + E)。
class Graph
{
    // 起点编号已经保存在 vertices_ 的键中，每条边只需保存终点和权重。
    struct Edge
    {
        int target;
        unsigned int weight;
    };
    // 同一顶点的出边按插入顺序存放。例如上图中顶点 1 的第一个邻居是 2。
    typedef std::vector<Edge> EdgeList;

    // key 是顶点编号，可以不连续。value 是从该顶点出发的所有边。
    // unordered_map 便于按编号查找顶点，遍历顶点时不保证按编号排序。
    std::unordered_map<int, EdgeList> vertices_;
    // 等于所有 EdgeList 的长度之和。每次增删边时同步更新，查询总数只需 O(1)。
    unsigned int edge_count_ = 0;

    // 在一个起点的出边中按终点查找，最多检查 d 条边。
    // 返回值指向 vector 内的元素，修改该列表后指针可能失效。
    static const Edge* find_edge(const EdgeList& edges, int target)
    {
        for (const auto& edge : edges)
        {
            if (edge.target == target)
                return &edge;
        }
        return nullptr;
    }

    // 删除指定终点的边。vector 会前移后续元素，保留其相对顺序，耗时 O(d)。
    // 同一终点最多匹配一次。只有找到并删除了边才减少总数。
    void erase_edge(EdgeList& edges, int target)
    {
        const auto it = std::find_if(edges.begin(), edges.end(),
            [target](const Edge& edge) { return edge.target == target; });
        if (it != edges.end())
        {
            edges.erase(it);
            --edge_count_;
        }
    }

public:
    // 以下返回 int 的接口正常完成时均返回 0，包括重复插入或删除不存在的元素。
    Graph() = default;
    // node_count 是预计的顶点数，用于减少哈希表扩容次数。构造后图仍为空。
    Graph(unsigned int node_count) { vertices_.reserve(node_count); }
    ~Graph() = default;

    // 保留原有初始化接口。构造完成即可使用，再次调用 init 会清空已有数据。
    int init() { return clear(); }

    // 移除所有顶点及其出边。各顶点的 vector 随顶点一起销毁。
    int clear()
    {
        vertices_.clear();
        edge_count_ = 0;
        return 0;
    }

    // operator[] 在编号不存在时创建一个空出边列表，已有顶点的出边保持不变。
    int insert_vertex(int id)
    {
        vertices_[id];
        return 0;
    }

    // 按 next_node 的顺序导入新顶点的出边。若编号已存在，整条输入链表都会被忽略。
    int insert_vertex(const VERTEX_TYPE& vertex)
    {
        if (vertices_.find(vertex.data) != vertices_.end())
            return 0;
        insert_vertex(vertex.data);
        for (const auto* edge = vertex.next_node; edge; edge = edge->next_node)
            insert_edge(vertex.data, edge->data, edge->weight);
        return 0;
    }

    // 未指定权重时，添加一条权重为 1 的 source -> target。
    int insert_edge(int source, int target)
    {
        return insert_edge(source, target, 1);
    }

    // 此重载只读取 vertex.data 作为起点，不导入或修改 vertex.next_node。
    int insert_edge(VERTEX_TYPE& vertex, int target)
    {
        return insert_edge(vertex.data, target);
    }

    // 自动创建缺失的端点。重复插入时保留原权重和顺序，边数不变。
    // 例如对上图再次调用 insert_edge(1, 2, 99)，边权仍为 10，边数仍为 3。
    int insert_edge(int source, int target, unsigned int weight)
    {
        // 用引用直接修改图中保存的出边列表，避免复制整个 vector。
        auto& edges = vertices_[source];
        if (find_edge(edges, target))
            return 0;
        // 新增边之前检查计数上限，防止无符号整数加 1 后回到 0。
        if (edge_count_ == std::numeric_limits<unsigned int>::max())
            throw std::length_error("Graph edge count overflow");

        // 终点即使没有出边，也应出现在顶点列表里。插入终点可能触发哈希表扩容，
        // 扩容会使迭代器失效，但上面取得的 edges 引用仍然有效。
        insert_vertex(target);
        edges.push_back({target, weight});
        ++edge_count_;
        return 0;
    }

    // 删除顶点及所有关联的边。例如移除上图中的 2，会删除 2 -> 3 和 1 -> 2，
    // 保留 1 -> 3 和孤立顶点 4。图中只存出边，查找所有入边需要扫描全图，耗时 O(V + E)。
    int remove_vertex(int id)
    {
        const auto it = vertices_.find(id);
        if (it == vertices_.end())
            return 0;

        // 先移除所有出边，再从其他顶点删除入边，自环只扣除一次。
        edge_count_ -= static_cast<unsigned int>(it->second.size());
        vertices_.erase(it);
        for (auto& vertex : vertices_)
            erase_edge(vertex.second, id);
        return 0;
    }

    int remove_vertex(const VERTEX_TYPE& vertex)
    {
        return remove_vertex(vertex.data);
    }

    // 只删除 source -> target，保留两个端点和可能存在的反向边。
    // 用 find 查找起点，避免删除一条不存在的边时意外创建顶点。
    int remove_edge(int source, int target)
    {
        const auto it = vertices_.find(source);
        if (it != vertices_.end())
            erase_edge(it->second, target);
        return 0;
    }

    int remove_edge(const VERTEX_TYPE& vertex, int target)
    {
        return remove_edge(vertex.data, target);
    }

    // 两个列表查询都向 result 末尾追加数据。如只需本次结果，先调用 result.clear()。
    // adjacent_vertex_list 返回全部顶点编号，包括没有出边的顶点，顺序不固定，耗时 O(V)。
    int adjacent_vertex_list(std::vector<int>& result) const
    {
        for (const auto& vertex : vertices_)
            result.push_back(vertex.first);
        return 0;
    }

    // 按插入顺序追加 source 的所有直接邻居，耗时 O(d)。起点不存在时保留原结果。
    // 例如上图中 result 初始为空，调用 get_vertex_edge_list(1, result) 后得到 [2, 3]。
    int get_vertex_edge_list(int source, std::vector<int>& result) const
    {
        const auto it = vertices_.find(source);
        if (it != vertices_.end())
        {
            for (const auto& edge : it->second)
                result.push_back(edge.target);
        }
        return 0;
    }

    unsigned int get_edge_num() const { return edge_count_; }

    // 只检查是否存在一条直接的有向边，耗时 O(d)。例如上图中 1 -> 2 为真，2 -> 1 为假。
    bool is_adjacent(int source, int target) const
    {
        const auto it = vertices_.find(source);
        return it != vertices_.end() && find_edge(it->second, target);
    }

    // 找到边时把权重写入 weight 并返回 true。边不存在时返回 false，weight 保持原值。
    // 边权可以是 0，因此应通过返回值判断查询是否成功。
    bool get_edge_weight(int source, int target, unsigned int& weight) const
    {
        const auto it = vertices_.find(source);
        if (it == vertices_.end())
            return false;
        const Edge* edge = find_edge(it->second, target);
        if (!edge)
            return false;
        weight = edge->weight;
        return true;
    }
};
}

#endif

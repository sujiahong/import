#ifdef NDEBUG
#undef NDEBUG
#endif
#include "data_structure/simple_graph.hpp"
#include <algorithm>
#include <cassert>
#include <vector>

using su::Graph;

static std::vector<int> vertices(const Graph& graph)
{
    std::vector<int> result;
    graph.adjacent_vertex_list(result);
    std::sort(result.begin(), result.end());
    return result;
}

static std::vector<int> neighbors(const Graph& graph, int source)
{
    std::vector<int> result;
    graph.get_vertex_edge_list(source, result);
    return result;
}

static void test_insert_and_remove_edges()
{
    Graph graph(4);
    assert(vertices(graph).empty());
    assert(graph.insert_vertex(1) == 0);
    assert(graph.insert_edge(1, 2) == 0);
    assert(graph.is_adjacent(1, 2) && !graph.is_adjacent(2, 1));
    assert(graph.get_edge_num() == 1);
    assert(vertices(graph) == std::vector<int>({1, 2}));

    graph.insert_vertex(1);
    graph.insert_edge(1, 2, 99);
    graph.insert_edge(1, 3, 0);
    graph.insert_edge(1, 4);
    graph.insert_edge(1, 5);
    unsigned int weight = 42;
    assert(graph.get_edge_weight(1, 2, weight) && weight == 1);
    assert(graph.get_edge_weight(1, 3, weight) && weight == 0);
    assert(!graph.get_edge_weight(2, 1, weight) && weight == 0);
    assert(graph.get_edge_num() == 4);

    // 分别删除首条、中间、末条和最后剩下的一条边。
    graph.remove_edge(1, 2);
    assert(neighbors(graph, 1) == std::vector<int>({3, 4, 5}));
    graph.remove_edge(1, 4);
    assert(neighbors(graph, 1) == std::vector<int>({3, 5}));
    graph.remove_edge(1, 5);
    graph.remove_edge(1, 5);
    graph.remove_edge(99, 1);
    assert(graph.get_edge_num() == 1 && graph.is_adjacent(1, 3));
    graph.remove_edge(1, 3);
    assert(graph.get_edge_num() == 0 && vertices(graph).size() == 5);
    graph.insert_edge(1, 2);
    assert(graph.is_adjacent(1, 2));
}

static void test_remove_vertex()
{
    Graph graph;
    graph.insert_edge(1, 2);
    graph.insert_edge(2, 1);
    graph.insert_edge(2, 2);
    graph.insert_edge(2, 3);
    graph.insert_edge(3, 2);
    graph.insert_edge(3, 1);
    graph.insert_vertex(-1);
    assert(graph.get_edge_num() == 6);

    graph.remove_vertex(2);
    graph.remove_vertex(2);
    assert(vertices(graph) == std::vector<int>({-1, 1, 3}));
    assert(neighbors(graph, 1).empty() && neighbors(graph, 2).empty());
    assert(neighbors(graph, 3) == std::vector<int>({1}));
    assert(graph.get_edge_num() == 1);

    graph.remove_vertex(1);
    assert(graph.get_edge_num() == 0 && !graph.is_adjacent(3, 1));
    graph.remove_vertex(-1);
    assert(vertices(graph) == std::vector<int>({3}));
}

static void test_vertex_input_and_copy()
{
    Graph graph;
    {
        su::EDGE_NODE_TYPE first, second;
        first.data = 7;
        first.weight = 12;
        first.next_node = &second;
        second.data = 8;
        su::VERTEX_TYPE vertex;
        vertex.data = 6;
        vertex.next_node = &first;
        graph.insert_vertex(vertex);
        graph.insert_vertex(vertex);
        graph.insert_edge(vertex, 9);
        graph.remove_edge(vertex, 8);
        assert(vertex.next_node == &first && first.next_node == &second);
        first.data = 0;
    }

    // 外部链表离开作用域后，图仍拥有独立的边数据。
    unsigned int weight = 0;
    assert(graph.get_edge_weight(6, 7, weight) && weight == 12);
    assert(graph.get_edge_num() == 2);
    std::vector<int> result = {-1};
    graph.get_vertex_edge_list(6, result);
    graph.get_vertex_edge_list(999, result);
    assert(result == std::vector<int>({-1, 7, 9}));

    Graph copy = graph;
    Graph assigned;
    assigned.insert_edge(10, 11);
    assigned = graph;
    assert(!assigned.is_adjacent(10, 11));
    su::Vertex vertex;
    vertex.data = 6;
    copy.remove_vertex(vertex);
    assert(copy.get_edge_num() == 0);
    assert(assigned.clear() == 0 && assigned.clear() == 0);
    assert(vertices(assigned).empty() && assigned.get_edge_num() == 0);
    assert(graph.get_edge_num() == 2 && graph.is_adjacent(6, 7));
    assert(graph.init() == 0 && vertices(graph).empty() && graph.get_edge_num() == 0);
    graph.insert_edge(vertex, 42);
    assert(graph.is_adjacent(6, 42) && vertex.next_node == nullptr);
}

int main()
{
    test_insert_and_remove_edges();
    test_remove_vertex();
    test_vertex_input_and_copy();
}

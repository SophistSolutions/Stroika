# Stroika::Foundation::[Containers](../)::Factory

Generally Strioka users don't need to be concerned with container factories. But when you create
a container without specifcying the backend data structure to represent it, an appropriate backend
is constructed automatically.

~~~
Sequence<int> x;  // the Sequence_Factory is used automatically to pick the appropriate data structure to implement the Sequence
~~~

You can override how this defaulting is done in this particular case by using
~~~
Sequence<int> x = Concrete::Sequence_DoublyLinkedList<int>{};
~~~

or change All sequeunce default constructors by replacing the factory

~~~
 Sequence_Factory<int>::sThe = Sequence_Factory<int>{[] () -> Sequence<int> { return Concrete::Sequence_DoublyLinkedList<int>{}; }};
 Sequence<int> x;  // now this is using Sequence_DoublyLinkedList<int>
~~~


- Design Notes

  A factory's sThe can be replaced at any time, from any thread: it holds its function - a plain function pointer, not
  a std::function - in an atomic, so constructing a container costs one atomic load, and no lock.


- Modules
  - [Association_Factory.h](Association_Factory.h)
  - [Bijection_Factory.h](Bijection_Factory.h)
  - [Collection_Factory.h](Collection_Factory.h)
  - [DenseDataHyperRectangle_Factory.h](DenseDataHyperRectangle_Factory.h)
  - [Deque_Factory.h](Deque_Factory.h)
  - [KeyedCollection_Factory.h](KeyedCollection_Factory.h)
  - [Mapping_Factory.h](Mapping_Factory.h)
  - [MultiSet_Factory.h](MultiSet_Factory.h)
  - [Queue_Factory.h](Queue_Factory.h)
  - [Sequence_Factory.h](Sequence_Factory.h)
  - [SequencedAssociation_Factory.h](SequencedAssociation_Factory.h)
  - [SequencedMapping_Factory.h](SequencedMapping_Factory.h)
  - [Set_Factory.h](Set_Factory.h)
  - [SortedAssociation_Factory.h](SortedAssociation_Factory.h)
  - [SortedCollection_Factory.h](SortedCollection_Factory.h)
  - [SortedKeyedCollection_Factory.h](SortedKeyedCollection_Factory.h)
  - [SortedMapping_Factory.h](SortedMapping_Factory.h)
  - [SortedMultiSet_Factory.h](SortedMultiSet_Factory.h)
  - [SortedSet_Factory.h](SortedSet_Factory.h)
  - [SparseDataHyperRectangle_Factory.h](SparseDataHyperRectangle_Factory.h)
  - [Stack_Factory.h](Stack_Factory.h)


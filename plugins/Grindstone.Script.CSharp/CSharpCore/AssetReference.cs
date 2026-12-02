using System.Runtime.InteropServices;

namespace Grindstone {
	[System.Serializable, StructLayout(LayoutKind.Sequential)]
	public struct AssetReference<T> where T : unmanaged {
		public System.Guid uuid;

        #region Properties
		public readonly bool IsValid => uuid == Guid.Empty;
        #endregion

        #region Public Methods
		public static bool operator ==(AssetReference<T> a, AssetReference<T> b) {
			return Equals(a, b);
		}
		public static bool operator !=(AssetReference<T> a, AssetReference<T> b) {
			return NotEquals(a, b);
		}
		public static implicit operator bool(AssetReference<T> compRef) {
			return compRef.IsValid;
		}

		private static bool Equals(AssetReference<T> a, AssetReference<T> b) {
			return (a.uuid == b.uuid);
		}
		private static bool NotEquals(AssetReference<T> foo, AssetReference<T> fooB) {
			return !Equals(foo, fooB);
		}

		public readonly override bool Equals(object? obj) {
			if (obj == null) return false;
			if (obj.GetType() != typeof(AssetReference<T>)) return false;
			return Equals(this, obj);
		}

		public readonly override int GetHashCode() {
			return HashCode.Combine(uuid.GetHashCode());
		}

		public override string ToString() {
			return $"AssetReference<{typeof(T).ToString()}>({uuid.ToString()})";
		}
        #endregion
	};
}

import { BrowserRouter, Routes, Route, Navigate } from 'react-router-dom';
import UserDashboard from './UserDashboard';
import AdminDashboard from './components/Admin/AdminDashboard';
import AuthPage from './components/AuthPage';
import { getAuth } from './services/api';
function ProtectedRoute({ children, requireAdmin = false }) {
  const { token, role } = getAuth();
  if (!token) return <Navigate to="/auth" replace />;
  if (requireAdmin && role !== 'admin') return <Navigate to="/user" replace />;
  return children;
}
 
export default function App() {
  return (
    <BrowserRouter>
      <Routes>
        <Route path="/auth" element={<AuthPage />} />
        <Route path="/user" element={<ProtectedRoute><UserDashboard /></ProtectedRoute>} />
        <Route path="/admin" element={<ProtectedRoute requireAdmin><AdminDashboard /></ProtectedRoute>} />
        {/* "/" và mọi đường dẫn lạ -> trang tìm đường (ProtectedRoute sẽ chuyển về /auth nếu chưa đăng nhập) */}
        <Route path="*" element={<Navigate to="/user" replace />} />
      </Routes>
    </BrowserRouter>
  );
}
